#include "employe.h"

#include <QAction>
#include <QCamera>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDebug>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QRegion>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <QtGlobal>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QCameraDevice>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QVideoFrame>
#include <QVideoSink>
#else
#include <QCameraInfo>
#endif

// ###########################################################################
//  PARTIE 1 : EMPLOYE (modele, acces Oracle)
// ###########################################################################
namespace {

QString g_erreur;

bool executer(QSqlQuery &q)
{
    if (q.exec())
        return true;
    g_erreur = q.lastError().text();
    qDebug() << "Erreur SQL :" << g_erreur;
    return false;
}

// ---- schema reel de la table EMPLOYE (base commune de l'equipe) ----
// La base partagee peut nommer certaines colonnes autrement :
//   role : ROLE_ACCES ou ROLE          emploi du temps : EMPLOI_TEMPS ou GARDE
// On lit user_tab_columns une fois et on utilise les noms qui existent vraiment.
struct Schema
{
    bool    pret = false;
    QString role = "ROLE_ACCES";
    QString emploi = "EMPLOI_TEMPS";
    bool    calJour = true;     // colonne JOUR  (dernier jour planifie)
    bool    calGarde = true;    // colonne GARDE (derniere garde planifiee) si elle n'est pas l'emploi du temps
};
Schema g_schema;

struct ColInfo { QString type; int longueur = 0; };

QMap<QString, ColInfo> colonnesEmploye()
{
    QMap<QString, ColInfo> cols;
    QSqlQuery q;
    if (!q.exec("SELECT column_name, data_type, data_length FROM user_tab_columns WHERE table_name = 'EMPLOYE'")) {
        g_erreur = q.lastError().text();
        qDebug() << "Erreur SQL :" << g_erreur;
        return cols;
    }
    while (q.next())
        cols.insert(q.value(0).toString().toUpper(), {q.value(1).toString().toUpper(), q.value(2).toInt()});
    return cols;
}

void detecterSchema()
{
    const QMap<QString, ColInfo> c = colonnesEmploye();
    g_schema.role   = c.contains("ROLE_ACCES") ? "ROLE_ACCES" : (c.contains("ROLE") ? "ROLE" : "ROLE_ACCES");
    g_schema.emploi = c.contains("EMPLOI_TEMPS") ? "EMPLOI_TEMPS" : (c.contains("GARDE") ? "GARDE" : "EMPLOI_TEMPS");
    g_schema.calJour  = c.contains("JOUR");
    g_schema.calGarde = c.contains("GARDE") && g_schema.emploi != "GARDE";
    g_schema.pret = !c.isEmpty();
    qDebug() << "EMPLOYE : role =" << g_schema.role << "| emploi du temps =" << g_schema.emploi;
}

const Schema &schema()
{
    if (!g_schema.pret)
        detecterSchema();
    return g_schema;
}

// "Chef de centre", "chef", "CHEF" -> CHEF ; "Responsable RH", "rh" -> RH ; sinon EMPLOYE
QString normRole(const QString &v)
{
    const QString r = v.trimmed().toUpper();
    if (r.startsWith("CHEF") || r == "ADMIN") return "CHEF";
    if (r == "RH" || r.contains("RH") || r.startsWith("RESPONSABLE")) return "RH";
    return "EMPLOYE";
}

// Nouvel identifiant : sequence seq_employe, jamais inferieur a MAX(id_employe) + 1
// (la base est partagee : des lignes peuvent avoir ete inserees sans la sequence)
int nouvelId()
{
    int seq = 0, mx = 0;
    QSqlQuery q;
    if (q.exec("SELECT seq_employe.NEXTVAL FROM DUAL") && q.next())
        seq = q.value(0).toInt();
    QSqlQuery m;
    if (m.exec("SELECT NVL(MAX(id_employe), 0) FROM EMPLOYE") && m.next())
        mx = m.value(0).toInt();
    return qMax(seq, mx + 1);
}

// ---- calendrier de travail : stocke dans EMPLOYE.PLANNING_JOUR ----
// Format : "yyyyMMdd:X,yyyyMMdd:X,..."  avec X = J (jour) / N (nuit) / A (astreinte week-end)
QString codeDeGarde(const QString &garde)
{
    if (garde.startsWith("Garde de jour")) return "J";
    if (garde.startsWith("Garde de nuit")) return "N";
    return "A";
}

QString gardeDeCode(const QString &code)
{
    if (code == "J") return "Garde de jour (08h-20h)";
    if (code == "N") return "Garde de nuit (20h-08h)";
    return "Astreinte week-end";
}

QMap<QDate, QString> decoder(const QString &texte)
{
    QMap<QDate, QString> res;
    const QStringList parts = texte.split(',', Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        const QStringList kv = p.trimmed().split(':');
        if (kv.size() != 2) continue;
        const QDate d = QDate::fromString(kv[0], "yyyyMMdd");
        if (d.isValid())
            res.insert(d, gardeDeCode(kv[1]));
    }
    return res;
}

QString encoder(const QMap<QDate, QString> &plan)
{
    QStringList parts;
    for (auto it = plan.cbegin(); it != plan.cend(); ++it)
        parts << it.key().toString("yyyyMMdd") + ":" + codeDeGarde(it.value());
    return parts.join(',');
}

// Lit le planning d'un employe. Retourne false en cas d'erreur SQL.
bool lirePlan(int idEmploye, QMap<QDate, QString> &plan)
{
    plan.clear();
    QSqlQuery q;
    q.prepare("SELECT planning_jour FROM EMPLOYE WHERE id_employe = :id");
    q.bindValue(":id", idEmploye);
    if (!executer(q))
        return false;
    if (q.next())
        plan = decoder(q.value(0).toString());
    return true;
}

// Ecrit le planning complet ; JOUR / GARDE = dernier jour planifie (ou NULL si vide).
bool ecrirePlan(int idEmploye, const QMap<QDate, QString> &plan)
{
    const Schema &s = schema();
    QStringList set;
    set << (plan.isEmpty() ? "planning_jour = NULL" : "planning_jour = :p");
    if (s.calJour)  set << (plan.isEmpty() ? "jour = NULL" : "jour = TO_DATE(:j, 'YYYY-MM-DD')");
    if (s.calGarde) set << (plan.isEmpty() ? "garde = NULL" : "garde = :g");

    QSqlQuery q;
    q.prepare("UPDATE EMPLOYE SET " + set.join(", ") + " WHERE id_employe = :id");
    if (!plan.isEmpty()) {
        q.bindValue(":p", encoder(plan));
        if (s.calJour)  q.bindValue(":j", plan.lastKey().toString("yyyy-MM-dd"));
        if (s.calGarde) q.bindValue(":g", plan.last());
    }
    q.bindValue(":id", idEmploye);
    if (!executer(q))
        return false;
    if (q.numRowsAffected() == 0) {
        g_erreur = "Aucun employé avec cet identifiant.";
        return false;
    }
    return true;
}

// ---- mot de passe : "sel:sha256(sel + mot de passe)" ----
QString hacher(const QString &mdp, const QString &sel = QString())
{
    const QString s = sel.isEmpty() ? QUuid::createUuid().toString(QUuid::Id128).left(16) : sel;
    const QByteArray h = QCryptographicHash::hash((s + mdp).toUtf8(), QCryptographicHash::Sha256).toHex();
    return s + ":" + QString::fromLatin1(h);
}

bool verifier(const QString &mdp, const QString &stockeBrut)
{
    const QString stocke = stockeBrut.trimmed();
    if (stocke.isEmpty() || mdp.isEmpty()) return false;
    const int i = stocke.indexOf(':');
    if (i > 0 && stocke.size() == i + 1 + 64)          // format de l'application : sel:hash
        return hacher(mdp, stocke.left(i)) == stocke;
    return stocke == mdp;                              // compte saisi a la main dans SQL Developer
}

// "Éloïse Ben Ali" -> "eloisebenali" : minuscules, sans accents ni espaces
QString slug(const QString &s)
{
    const QString n = s.normalized(QString::NormalizationForm_D);
    QString out;
    for (const QChar c : n) {
        if (c.category() == QChar::Mark_NonSpacing) continue;
        if (c.isLetterOrNumber()) out += c.toLower();
    }
    return out;
}

// prenom.nom ; si deja pris : prenom.nom2, prenom.nom3 ...
QString usernameLibre(const QString &nom, const QString &prenom, int idExclu)
{
    const QString base = slug(prenom) + "." + slug(nom);
    for (int n = 1; n < 1000; ++n) {
        const QString cand = n == 1 ? base : base + QString::number(n);
        QSqlQuery q;
        q.prepare("SELECT COUNT(*) FROM EMPLOYE WHERE LOWER(username) = :u AND id_employe <> :id");
        q.bindValue(":u", cand);
        q.bindValue(":id", idExclu);
        if (!executer(q)) return cand;
        if (q.next() && q.value(0).toInt() == 0) return cand;
    }
    return base;
}

Employe trouverParId(int id, bool &ok)
{
    ok = false;
    const QVector<Employe> tous = Employe::chargerTous();
    for (const Employe &e : tous)
        if (e.getId() == id) { ok = true; return e; }
    return Employe();
}

} // namespace

Employe::Employe(int id, const QString &nom, const QString &prenom, const QString &photo,
                 int grade, const QString &specialite, const QString &telephone,
                 const QString &statut, const QString &garde, bool volontaire)
    : id(id), nom(nom), prenom(prenom), photo(photo), grade(grade),
    specialite(specialite), telephone(telephone), statut(statut),
    garde(garde), volontaire(volontaire)
{
}

QString Employe::derniereErreur() { return g_erreur; }

// ---------------------------------------------------------------- Ajouter
bool Employe::ajouter()
{
    if (faceTemplate.isEmpty() || codeAcces.isEmpty()) {
        g_erreur = "Le Face ID est obligatoire : enregistrez le visage de l'employé.";
        return false;
    }
    const Schema &s = schema();
    username = usernameLibre(nom, prenom, 0);
    const int nouvel = nouvelId();

    QSqlQuery q;
    q.prepare(QString("INSERT INTO EMPLOYE (id_employe, nom, prenom, photo, grade, specialite, "
                      "telephone, statut, %1, volontaire, %2, username, "
                      "mot_de_passe, face_template) "
                      "VALUES (:id, :nom, :prenom, :photo, :grade, :specialite, "
                      ":tel, :statut, :garde, :vol, :role, :user, :mdp, :face)")
                  .arg(s.emploi, s.role));
    q.bindValue(":id", nouvel);
    q.bindValue(":nom", nom);
    q.bindValue(":prenom", prenom);
    q.bindValue(":photo", photo);
    q.bindValue(":grade", QString::number(grade));
    q.bindValue(":specialite", specialite);
    q.bindValue(":tel", telephone);
    q.bindValue(":statut", statut);
    q.bindValue(":garde", garde);
    q.bindValue(":vol", volontaire ? 1 : 0);
    q.bindValue(":role", role);
    q.bindValue(":user", username);
    q.bindValue(":mdp", hacher(codeAcces));
    q.bindValue(":face", faceTemplate);
    if (!executer(q))
        return false;
    id = nouvel;
    return true;
}

// ---------------------------------------------------------------- Afficher
QSqlQueryModel *Employe::afficher()
{
    const Schema &s = schema();
    auto *model = new QSqlQueryModel;
    model->setQuery(QString("SELECT id_employe, nom, prenom, photo, grade, specialite, telephone, "
                            "statut, %1 AS emploi_temps, volontaire, %2 AS role_acces, username, "
                            "CASE WHEN face_template IS NULL THEN 0 ELSE 1 END AS face_id "
                            "FROM EMPLOYE ORDER BY id_employe")
                        .arg(s.emploi, s.role));
    if (model->lastError().isValid()) {
        g_erreur = model->lastError().text();
        qDebug() << "Erreur SQL :" << g_erreur;
    }
    // le pilote ODBC charge les lignes par paquets : on recupere tout
    while (model->canFetchMore())
        model->fetchMore();

    model->setHeaderData(0, Qt::Horizontal, QObject::tr("ID"));
    model->setHeaderData(1, Qt::Horizontal, QObject::tr("Nom"));
    model->setHeaderData(2, Qt::Horizontal, QObject::tr("Prénom"));
    model->setHeaderData(3, Qt::Horizontal, QObject::tr("Photo"));
    model->setHeaderData(4, Qt::Horizontal, QObject::tr("Grade"));
    model->setHeaderData(5, Qt::Horizontal, QObject::tr("Spécialité"));
    model->setHeaderData(6, Qt::Horizontal, QObject::tr("Téléphone"));
    model->setHeaderData(7, Qt::Horizontal, QObject::tr("Statut"));
    model->setHeaderData(8, Qt::Horizontal, QObject::tr("Emploi du temps"));
    model->setHeaderData(9, Qt::Horizontal, QObject::tr("Volontaire"));
    model->setHeaderData(10, Qt::Horizontal, QObject::tr("Rôle"));
    model->setHeaderData(11, Qt::Horizontal, QObject::tr("Nom d'utilisateur"));
    model->setHeaderData(12, Qt::Horizontal, QObject::tr("Face ID"));
    return model;
}

// ---------------------------------------------------------------- Supprimer
bool Employe::supprimer(int idEmp)
{
    QSqlDatabase db = QSqlDatabase::database();
    db.transaction();

    // On retire d'abord les liens (cles etrangeres) avec les autres modules.
    // Si une de ces tables n'existe pas encore, l'erreur est ignoree.
    QSqlQuery q;
    q.prepare("DELETE FROM PARTICIPER WHERE id_employe = :id");
    q.bindValue(":id", idEmp);
    q.exec();

    q.prepare("DELETE FROM ANIMER WHERE id_employe = :id");
    q.bindValue(":id", idEmp);
    q.exec();

    q.prepare("DELETE FROM EMPLOYE WHERE id_employe = :id");
    q.bindValue(":id", idEmp);
    bool ok = executer(q);
    if (ok && q.numRowsAffected() == 0) {
        g_erreur = "Aucun employé avec cet identifiant.";
        ok = false;
    }

    if (ok) db.commit(); else db.rollback();
    return ok;
}

// ---------------------------------------------------------------- Modifier
bool Employe::modifier()
{
    const Schema &s = schema();
    username = usernameLibre(nom, prenom, id);

    QSqlQuery q;
    const bool nouveauFace = !faceTemplate.isEmpty() && !codeAcces.isEmpty();
    q.prepare(QString("UPDATE EMPLOYE SET nom = :nom, prenom = :prenom, photo = :photo, "
                      "grade = :grade, specialite = :specialite, telephone = :tel, "
                      "statut = :statut, %1 = :garde, volontaire = :vol, "
                      "%2 = :role, username = :user%3 "
                      "WHERE id_employe = :id")
                  .arg(s.emploi, s.role,
                       nouveauFace ? QString(", mot_de_passe = :mdp, face_template = :face") : QString()));
    q.bindValue(":nom", nom);
    q.bindValue(":prenom", prenom);
    q.bindValue(":photo", photo);
    q.bindValue(":grade", QString::number(grade));
    q.bindValue(":specialite", specialite);
    q.bindValue(":tel", telephone);
    q.bindValue(":statut", statut);
    q.bindValue(":garde", garde);
    q.bindValue(":vol", volontaire ? 1 : 0);
    q.bindValue(":role", role);
    q.bindValue(":user", username);
    if (nouveauFace) {
        q.bindValue(":mdp", hacher(codeAcces));
        q.bindValue(":face", faceTemplate);
    }
    q.bindValue(":id", id);
    return executer(q);
}

// ---------------------------------------------------------------- Outils
bool Employe::changerStatut(int id, const QString &statut)
{
    QSqlQuery q;
    q.prepare("UPDATE EMPLOYE SET statut = :statut WHERE id_employe = :id");
    q.bindValue(":statut", statut);
    q.bindValue(":id", id);
    return executer(q);
}

bool Employe::changerGarde(int id, const QString &garde)
{
    QSqlQuery q;
    q.prepare(QString("UPDATE EMPLOYE SET %1 = :garde WHERE id_employe = :id").arg(schema().emploi));
    q.bindValue(":garde", garde);
    q.bindValue(":id", id);
    return executer(q);
}

bool Employe::changerGardes(const QVector<QPair<int, QString>> &liste)
{
    QSqlDatabase db = QSqlDatabase::database();
    db.transaction();
    bool ok = true;
    for (const auto &p : liste) {
        QSqlQuery q;
        q.prepare(QString("UPDATE EMPLOYE SET %1 = :garde WHERE id_employe = :id").arg(schema().emploi));
        q.bindValue(":garde", p.second);
        q.bindValue(":id", p.first);
        if (!executer(q)) { ok = false; break; }
    }
    if (ok) db.commit(); else db.rollback();
    return ok;
}

QVector<Employe> Employe::chargerTous()
{
    QVector<Employe> liste;
    QSqlQueryModel *m = Employe().afficher();

    for (int r = 0; r < m->rowCount(); ++r) {
        auto d = [&](int c) { return m->data(m->index(r, c)); };

        Employe e;
        e.id         = d(0).toInt();
        e.nom        = d(1).toString();
        e.prenom     = d(2).toString();
        e.photo      = d(3).toString();
        e.grade      = qBound(1, d(4).toString().trimmed().toInt(), 3);
        e.specialite = d(5).toString().isEmpty() ? QString("Fire") : d(5).toString();
        e.telephone  = d(6).toString();
        e.statut     = d(7).toString().isEmpty() ? QString("En service") : d(7).toString();
        e.garde      = d(8).toString().isEmpty() ? QString("Aucune") : d(8).toString();
        e.volontaire = d(9).toInt() == 1;
        e.role       = normRole(d(10).toString());
        e.username   = d(11).toString();
        e.faceEnregistre = d(12).toInt() == 1;
        liste.append(e);
    }
    delete m;
    return liste;
}

// ---------------------------------------------------------------- Calendrier de travail
// Plus de table PLANNING_JOUR : le calendrier est stocke dans les attributs de EMPLOYE
// (colonne PLANNING_JOUR = liste des jours, JOUR / GARDE = dernier jour planifie).
bool Employe::assurerTablePlanning()
{
    return true;   // rien a creer : tout est dans la table EMPLOYE
}

QMap<QDate, QString> Employe::chargerPlanning(int idEmploye)
{
    QMap<QDate, QString> res;
    lirePlan(idEmploye, res);
    return res;
}

bool Employe::affecterJour(int idEmploye, const QDate &jour, const QString &garde)
{
    QMap<QDate, QString> plan;
    if (!lirePlan(idEmploye, plan))
        return false;
    plan.insert(jour, garde);
    return ecrirePlan(idEmploye, plan);
}

bool Employe::retirerJour(int idEmploye, const QDate &jour)
{
    QMap<QDate, QString> plan;
    if (!lirePlan(idEmploye, plan))
        return false;
    plan.remove(jour);
    return ecrirePlan(idEmploye, plan);
}

// ---------------------------------------------------------------- Connexion / roles / Face ID
QString Employe::roleLabel(const QString &code)
{
    if (code == "CHEF") return "Chef de centre";
    if (code == "RH")   return "Responsable RH";
    return "Employé";
}

QString Employe::usernameBase(const QString &nom, const QString &prenom)
{
    return slug(prenom) + "." + slug(nom);
}

// Complete la table EMPLOYE de la base commune SANS rien supprimer ni renommer :
// ajoute seulement les colonnes manquantes, agrandit les colonnes trop courtes,
// cree la sequence seq_employe si elle n'existe pas.
bool Employe::preparerBase()
{
    QMap<QString, ColInfo> c = colonnesEmploye();
    if (c.isEmpty()) {
        if (g_erreur.isEmpty())
            g_erreur = "Table EMPLOYE introuvable pour cet utilisateur Oracle.";
        return false;
    }

    bool ok = true;
    auto ajoutCol = [&](const QString &col, const QString &def) {
        if (c.contains(col)) return;
        QSqlQuery a;
        if (!a.exec(QString("ALTER TABLE EMPLOYE ADD (%1 %2)").arg(col, def))) {
            g_erreur = a.lastError().text();
            qDebug() << "Erreur SQL :" << g_erreur;
            ok = false;
            return;
        }
        c.insert(col, {"VARCHAR2", 0});
    };
    auto agrandir = [&](const QString &col, int taille) {
        if (!c.contains(col)) return;
        const ColInfo info = c.value(col);
        if (info.type != "VARCHAR2" || info.longueur == 0 || info.longueur >= taille) return;
        QSqlQuery a;
        if (!a.exec(QString("ALTER TABLE EMPLOYE MODIFY (%1 VARCHAR2(%2))").arg(col).arg(taille)))
            qDebug() << "Erreur SQL :" << a.lastError().text();
    };

    ajoutCol("STATUT", "VARCHAR2(30) DEFAULT 'En service'");
    if (!c.contains("EMPLOI_TEMPS") && !c.contains("GARDE"))
        ajoutCol("EMPLOI_TEMPS", "VARCHAR2(100) DEFAULT 'Aucune'");
    ajoutCol("VOLONTAIRE", "NUMBER(1) DEFAULT 0");
    if (!c.contains("ROLE_ACCES") && !c.contains("ROLE"))
        ajoutCol("ROLE_ACCES", "VARCHAR2(20) DEFAULT 'EMPLOYE'");
    ajoutCol("USERNAME",      "VARCHAR2(101)");
    ajoutCol("MOT_DE_PASSE",  "VARCHAR2(100)");
    ajoutCol("FACE_TEMPLATE", "VARCHAR2(2000)");
    ajoutCol("PLANNING_JOUR", "VARCHAR2(4000)");      // utilises par le calendrier de travail
    ajoutCol("JOUR",          "DATE");
    if (c.contains("EMPLOI_TEMPS"))
        ajoutCol("GARDE",     "VARCHAR2(100)");

    // colonnes deja creees par un autre membre mais trop courtes
    agrandir("ROLE", 20);
    agrandir("ROLE_ACCES", 20);
    agrandir("USERNAME", 101);
    agrandir("MOT_DE_PASSE", 100);
    agrandir("FACE_TEMPLATE", 2000);
    agrandir("PLANNING_JOUR", 4000);

    // sequence des identifiants
    QSqlQuery sq;
    if (sq.exec("SELECT COUNT(*) FROM user_sequences WHERE sequence_name = 'SEQ_EMPLOYE'") && sq.next()
        && sq.value(0).toInt() == 0) {
        int depart = 1;
        QSqlQuery mx;
        if (mx.exec("SELECT NVL(MAX(id_employe), 0) + 1 FROM EMPLOYE") && mx.next())
            depart = qMax(1, mx.value(0).toInt());
        QSqlQuery cr;
        if (!cr.exec(QString("CREATE SEQUENCE seq_employe START WITH %1 INCREMENT BY 1").arg(depart)))
            qDebug() << "Erreur SQL :" << cr.lastError().text();
    }

    // contraintes : ignorees si elles existent deja (seulement sur nos propres colonnes)
    QSqlQuery r;
    if (c.contains("ROLE_ACCES"))
        r.exec("ALTER TABLE EMPLOYE ADD CONSTRAINT ck_emp_role CHECK (role_acces IN ('CHEF', 'RH', 'EMPLOYE'))");
    r.exec("CREATE UNIQUE INDEX ux_emp_username ON EMPLOYE (username)");

    detecterSchema();
    return ok;
}

bool Employe::creerChefParDefaut()
{
    const Schema &s = schema();
    QSqlQuery q;
    if (!q.exec(QString("SELECT COUNT(*) FROM EMPLOYE WHERE UPPER(TRIM(%1)) LIKE 'CHEF%' "
                        "AND username IS NOT NULL AND mot_de_passe IS NOT NULL").arg(s.role))) {
        g_erreur = q.lastError().text();
        return false;
    }
    if (q.next() && q.value(0).toInt() > 0)
        return false;                           // un chef existe deja

    const QString user = usernameLibre("Chef", "Rayen", 0);
    QSqlQuery ins;
    ins.prepare(QString("INSERT INTO EMPLOYE (id_employe, nom, prenom, photo, grade, specialite, telephone, "
                        "statut, %1, volontaire, %2, username, mot_de_passe) "
                        "VALUES (:id, 'Chef', 'Rayen', NULL, '3', 'Fire', '21600000000', "
                        "'En service', 'Aucune', 0, 'CHEF', :u, :p)").arg(s.emploi, s.role));
    ins.bindValue(":id", nouvelId());
    ins.bindValue(":u", user);
    ins.bindValue(":p", hacher("admin123"));
    return executer(ins);
}

bool Employe::authentifier(const QString &usernameSaisi, const QString &motDePasse, Employe &out)
{
    const QString user = usernameSaisi.trimmed().toLower();
    if (user.isEmpty() || motDePasse.isEmpty()) {
        g_erreur = "Saisissez le nom d'utilisateur et le mot de passe.";
        return false;
    }
    QSqlQuery q;
    q.prepare("SELECT id_employe, mot_de_passe FROM EMPLOYE WHERE LOWER(TRIM(username)) = :u");
    q.bindValue(":u", user);
    if (!executer(q)) return false;

    int id = -1;
    while (q.next()) {
        if (verifier(motDePasse, q.value(1).toString())) { id = q.value(0).toInt(); break; }
    }
    if (id < 0) {                                // meme message dans les deux cas
        g_erreur = "Nom d'utilisateur ou mot de passe incorrect.";
        return false;
    }
    bool trouve = false;
    out = trouverParId(id, trouve);
    if (!trouve) {
        g_erreur = "Compte introuvable (lecture de la table EMPLOYE impossible) : " + g_erreur;
        return false;
    }
    return true;
}

bool Employe::identifierParVisage(const QString &faceTemplate, const QString &usernameFiltre,
                                  Employe &out, double &score)
{
    score = 0.0;
    // la capture de connexion contient plusieurs variantes separees par ';'
    const QVector<QVector<float>> live = FaceTemplate::decodeList(faceTemplate);
    if (live.isEmpty()) {
        g_erreur = "Capture du visage invalide.";
        return false;
    }
    QString sql = "SELECT id_employe, face_template FROM EMPLOYE WHERE face_template IS NOT NULL";
    const QString filtre = usernameFiltre.trimmed().toLower();
    if (!filtre.isEmpty()) sql += " AND LOWER(TRIM(username)) = :u";
    QSqlQuery q;
    q.prepare(sql);
    if (!filtre.isEmpty()) q.bindValue(":u", filtre);
    if (!executer(q)) return false;

    int bestId = -1, nb = 0;
    double best = -1.0, second = -1.0;
    while (q.next()) {
        const QVector<float> stocke = FaceTemplate::decode(q.value(1).toString());
        if (stocke.isEmpty()) continue;
        ++nb;
        const double s = FaceTemplate::bestSimilarity(stocke, live);
        qDebug() << "Face ID : employe" << q.value(0).toInt() << "similarite" << s;
        if (s > best) { second = best; best = s; bestId = q.value(0).toInt(); }
        else if (s > second) second = s;
    }
    score = best;
    if (nb == 0) {
        g_erreur = filtre.isEmpty()
            ? "Aucun Face ID enregistré dans la base. Connectez-vous avec le nom d'utilisateur et le mot de passe, "
              "puis enregistrez le visage (bouton Modifier)."
            : QString("Aucun Face ID enregistré pour « %1 ».").arg(filtre);
        return false;
    }
    const QString detail = QString(" (ressemblance %1 %, minimum %2 %)")
                               .arg(qMax(0.0, best) * 100.0, 0, 'f', 0)
                               .arg(FaceTemplate::kThreshold * 100.0, 0, 'f', 0);
    if (bestId < 0 || best < FaceTemplate::kThreshold) {
        g_erreur = (filtre.isEmpty() ? "Visage non reconnu." : "Ce visage ne correspond pas à ce nom d'utilisateur.")
                   + detail;
        return false;
    }
    // sans nom d'utilisateur : refuse si deux visages sont presque aussi proches
    if (filtre.isEmpty() && second >= 0.0 && best - second < FaceTemplate::kMarge) {
        g_erreur = "Visage ambigu : saisissez aussi votre nom d'utilisateur.";
        return false;
    }
    bool trouve = false;
    out = trouverParId(bestId, trouve);
    if (!trouve) {
        g_erreur = "Compte introuvable (lecture de la table EMPLOYE impossible) : " + g_erreur;
        return false;
    }
    return true;
}

// ###########################################################################
//  PARTIE 2 : FENETRE CAMERA (FaceCaptureDialog)
// ###########################################################################
namespace {
constexpr int kScanDurationMs = 3000;
constexpr int kScanStepMs = 50;
constexpr int kAccWidth = 320;      // largeur de l'image moyenne (variantes de connexion)
}

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
QList<QVideoFrame::PixelFormat> FrameGrabber::supportedPixelFormats(QAbstractVideoBuffer::HandleType type) const
{
    Q_UNUSED(type);
    return {QVideoFrame::Format_RGB32, QVideoFrame::Format_ARGB32, QVideoFrame::Format_RGB24,
            QVideoFrame::Format_BGR24, QVideoFrame::Format_BGR32, QVideoFrame::Format_ARGB32_Premultiplied};
}

bool FrameGrabber::present(const QVideoFrame &frame)
{
    if (!frame.isValid())
        return false;
    QVideoFrame f(frame);
    if (!f.map(QAbstractVideoBuffer::ReadOnly))
        return false;
    const QImage::Format fmt = QVideoFrame::imageFormatFromPixelFormat(f.pixelFormat());
    QImage img;
    if (fmt != QImage::Format_Invalid)
        img = QImage(f.bits(), f.width(), f.height(), f.bytesPerLine(), fmt).copy();
    f.unmap();
    if (!img.isNull())
        emit frameReady(img);
    return true;
}
#endif

FaceCaptureDialog::FaceCaptureDialog(const QString &titre, const QString &consigne, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(titre);
    setModal(true);
    setStyleSheet("QDialog { background:#eef0f2; } QLabel { color:#37474f; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(8);

    auto *head = new QLabel("<b style='font-size:15px'>" + titre.toHtmlEscaped() + "</b>");
    root->addWidget(head);

    m_view = new QLabel;
    m_view->setFixedSize(640, 480);
    m_view->setAlignment(Qt::AlignCenter);
    m_view->setStyleSheet("background:#1b2631; color:#cfd8dc; border-radius:8px;");
    m_view->setText("Ouverture de la caméra…");
    root->addWidget(m_view, 0, Qt::AlignCenter);

    m_bar = new QProgressBar;
    m_bar->setRange(0, 100);
    m_bar->setTextVisible(false);
    m_bar->setFixedHeight(10);
    m_bar->setStyleSheet("QProgressBar{background:#e3e6e9;border:none;border-radius:5px;}"
                         "QProgressBar::chunk{background:#2e9e4f;border-radius:5px;}");
    root->addWidget(m_bar);

    m_status = new QLabel(consigne);
    m_status->setWordWrap(true);
    m_status->setAlignment(Qt::AlignCenter);
    root->addWidget(m_status);

    auto *btns = new QHBoxLayout;
    btns->addStretch();
    auto *cancel = new QPushButton("Annuler");
    cancel->setCursor(Qt::PointingHandCursor);
    cancel->setStyleSheet("QPushButton { background:#d9dcdf; color:#37474f; border:none; border-radius:6px; padding:8px 18px; }"
                          "QPushButton:hover { background:#c8ccd0; }");
    m_btnScan = new QPushButton("Scanner le visage");
    m_btnScan->setCursor(Qt::PointingHandCursor);
    m_btnScan->setEnabled(false);
    m_btnScan->setStyleSheet("QPushButton { background:#2f3e4e; color:white; border:none; border-radius:6px; padding:8px 18px; font-weight:bold; }"
                             "QPushButton:hover { background:#3d5166; } QPushButton:disabled { background:#9aa5b1; }");
    btns->addWidget(cancel);
    btns->addWidget(m_btnScan);
    root->addLayout(btns);

    m_scanTimer = new QTimer(this);
    m_scanTimer->setInterval(kScanStepMs);
    connect(m_scanTimer, &QTimer::timeout, this, &FaceCaptureDialog::tickScan);
    connect(m_btnScan, &QPushButton::clicked, this, &FaceCaptureDialog::startScan);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

    startCamera();
}

FaceCaptureDialog::~FaceCaptureDialog()
{
    stopCamera();
}

void FaceCaptureDialog::closeEvent(QCloseEvent *e)
{
    stopCamera();
    QDialog::closeEvent(e);
}

void FaceCaptureDialog::setStatus(const QString &text, const QString &color)
{
    m_status->setText(text);
    m_status->setStyleSheet(QString("color:%1; font-weight:bold;").arg(color));
}

void FaceCaptureDialog::startCamera()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QCameraDevice dev = QMediaDevices::defaultVideoInput();
    if (dev.isNull()) {
        m_view->setText("Aucune caméra détectée.");
        setStatus("⚠ Aucune caméra détectée. Branchez une webcam et vérifiez Paramètres Windows > Confidentialité > Caméra.", "#c62828");
        return;
    }
    m_camera = new QCamera(dev, this);
    m_session = new QMediaCaptureSession(this);
    m_session->setCamera(m_camera);
    m_sink = new QVideoSink(this);
    m_session->setVideoSink(m_sink);
    connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &f) { onFrame(f.toImage()); });
    connect(m_camera, &QCamera::errorOccurred, this, [this](QCamera::Error, const QString &msg) {
        m_cameraOk = false;
        m_btnScan->setEnabled(false);
        setStatus("⚠ Erreur caméra : " + msg, "#c62828");
    });
#else
    if (QCameraInfo::availableCameras().isEmpty()) {
        m_view->setText("Aucune caméra détectée.");
        setStatus("⚠ Aucune caméra détectée. Branchez une webcam et vérifiez Paramètres Windows > Confidentialité > Caméra.", "#c62828");
        return;
    }
    m_camera = new QCamera(QCameraInfo::defaultCamera(), this);
    m_grabber = new FrameGrabber(this);
    m_camera->setViewfinder(m_grabber);
    connect(m_grabber, &FrameGrabber::frameReady, this, &FaceCaptureDialog::onFrame);
    connect(m_camera, QOverload<QCamera::Error>::of(&QCamera::error), this, [this](QCamera::Error) {
        m_cameraOk = false;
        m_btnScan->setEnabled(false);
        setStatus("⚠ Erreur caméra : " + m_camera->errorString(), "#c62828");
    });
#endif
    m_camera->start();
}

void FaceCaptureDialog::stopCamera()
{
    m_scanTimer->stop();
    m_scanning = false;
    if (m_camera) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        if (m_sink) m_sink->disconnect(this);
#else
        if (m_grabber) m_grabber->disconnect(this);
#endif
        m_camera->stop();
    }
}

void FaceCaptureDialog::onFrame(const QImage &raw)
{
    if (raw.isNull()) return;
    if (!m_cameraOk) {
        m_cameraOk = true;
        if (!m_scanning)
            m_btnScan->setEnabled(true);
    }

    const QImage img = raw.convertToFormat(QImage::Format_RGB32).mirrored(true, false);   // effet miroir
    if (m_scanning) {
        m_lastOk = FaceTemplate::looksLikeFace(img);
        ++m_framesTotal;
        if (m_lastOk) {
            ++m_framesOk;
            m_samples.append(FaceTemplate::features(img));

            // image moyenne en gris (meme proportions que la camera)
            if (m_accW == 0) {
                m_accW = kAccWidth;
                m_accH = qMax(1, qRound(double(kAccWidth) * img.height() / qMax(1, img.width())));
                m_acc.fill(0.0f, m_accW * m_accH);
            }
            const QImage g = img.scaled(m_accW, m_accH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                 .convertToFormat(QImage::Format_Grayscale8);
            for (int y = 0; y < m_accH; ++y) {
                const uchar *line = g.constScanLine(y);
                float *dst = m_acc.data() + y * m_accW;
                for (int x = 0; x < m_accW; ++x) dst[x] += line[x];
            }
            ++m_accN;
        }
    }

    QImage out = img.scaled(m_view->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)
                     .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const double W = out.width(), H = out.height();
    const QRectF oval(W * (0.5 - FaceTemplate::kOvalRx), H * (0.5 - FaceTemplate::kOvalRy),
                      W * 2 * FaceTemplate::kOvalRx, H * 2 * FaceTemplate::kOvalRy);

    QColor c = Qt::white;
    if (m_scanning) c = m_lastOk ? QColor("#43d17a") : QColor("#ffb300");
    p.setPen(QPen(c, 3, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(oval);

    if (m_scanning) {                                     // ligne de balayage
        const double t = double(m_elapsedMs % 1000) / 1000.0;
        const double yy = oval.top() + oval.height() * (t < 0.5 ? t * 2 : (1 - t) * 2);
        p.setClipRegion(QRegion(oval.toAlignedRect(), QRegion::Ellipse));
        p.setPen(QPen(QColor(67, 209, 122, 230), 3));
        p.drawLine(QPointF(oval.left(), yy), QPointF(oval.right(), yy));
    }
    p.end();
    m_view->setPixmap(QPixmap::fromImage(out));
}

void FaceCaptureDialog::startScan()
{
    if (!m_cameraOk || m_scanning) return;
    m_scanning = true;
    m_elapsedMs = 0;
    m_framesTotal = 0;
    m_framesOk = 0;
    m_lastOk = false;
    m_samples.clear();
    m_template.clear();
    m_loginTemplates.clear();
    m_acc.clear();
    m_accW = m_accH = m_accN = 0;
    m_bar->setValue(0);
    m_btnScan->setEnabled(false);
    setStatus("Scan en cours… restez face à la caméra, sans bouger.");
    m_scanTimer->start();
}

void FaceCaptureDialog::tickScan()
{
    m_elapsedMs += kScanStepMs;
    m_bar->setValue(qMin(100, m_elapsedMs * 100 / kScanDurationMs));
    if (m_elapsedMs < kScanDurationMs) return;

    m_scanTimer->stop();
    m_scanning = false;

    const bool ok = m_framesTotal >= 8 && m_framesOk >= 8 && m_framesOk * 100 >= m_framesTotal * 60;
    if (!ok) {
        m_btnScan->setEnabled(true);
        m_bar->setValue(0);
        setStatus(m_framesTotal < 8
                      ? "⚠ Image de la caméra insuffisante. Réessayez."
                      : "⚠ Visage non détecté : placez-vous face à la caméra, dans l'ovale, avec une bonne lumière.",
                  "#c62828");
        return;
    }
    // gabarit a enregistrer : meme calcul que les visages deja en base
    const QVector<float> moyenne = FaceTemplate::average(m_samples);
    m_template = FaceTemplate::encode(moyenne);

    // variantes pour la connexion : image moyenne, visage un peu plus pres / loin / decale
    QVector<QVector<float>> vars;
    vars.append(moyenne);
    if (m_accN > 0) {
        QImage avg(m_accW, m_accH, QImage::Format_Grayscale8);
        for (int y = 0; y < m_accH; ++y) {
            uchar *line = avg.scanLine(y);
            const float *src = m_acc.constData() + y * m_accW;
            for (int x = 0; x < m_accW; ++x)
                line[x] = uchar(qBound(0, qRound(src[x] / m_accN), 255));
        }
        vars += FaceTemplate::variants(avg);
    }
    m_loginTemplates = FaceTemplate::encodeList(vars);

    m_samples.clear();
    m_acc.clear();
    setStatus("✔ Visage capturé.", "#1b6b2b");
    QTimer::singleShot(600, this, [this] { stopCamera(); accept(); });
}

// ###########################################################################
//  PARTIE 3 : FENETRE DE CONNEXION (LoginDialog)
// ###########################################################################
namespace {

// Panneau gauche : image sidebar.png (ancree en bas) + voile rouge + logo + slogans
class SidePanel : public QWidget
{
public:
    explicit SidePanel(QWidget *parent = nullptr)
        : QWidget(parent),
          m_side(QPixmap(":/employee/images/sidebar.png")),
          m_logo(QPixmap(":/employee/images/logo.png"))
    {
        setFixedWidth(373);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(), QColor("#7a0f0f"));
        if (!m_side.isNull()) {
            const QPixmap s = m_side.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            p.drawPixmap((width() - s.width()) / 2, height() - s.height(), s);
        }
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0.0, QColor(176, 18, 18, 235));
        g.setColorAt(0.5, QColor(150, 14, 14, 90));
        g.setColorAt(1.0, QColor(0, 0, 0, 170));
        p.fillRect(rect(), g);

        const int cx = width() / 2;
        if (!m_logo.isNull()) {
            const QPixmap l = m_logo.scaled(150, 150, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            p.drawPixmap(cx - l.width() / 2, 50, l);
        }

        p.setPen(Qt::white);
        QFont f = font();
        f.setBold(true);
        f.setPixelSize(28);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
        p.setFont(f);
        p.drawText(QRect(0, 225, width(), 40), Qt::AlignCenter, "FIRE STATION");

        f.setPixelSize(13);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 1.2);
        p.setFont(f);
        p.drawText(QRect(0, 268, width(), 24), Qt::AlignCenter, "PRÊTS · PROTÉGER · SAUVER");

        f.setPixelSize(15);
        f.setLetterSpacing(QFont::AbsoluteSpacing, 0.5);
        p.setFont(f);
        p.drawText(QRect(0, height() - 56, width(), 28), Qt::AlignCenter, "Ensemble pour sauver des vies");
    }

private:
    QPixmap m_side, m_logo;
};

// Icone "oeil" (mot de passe visible / masque), dessinee par code
QIcon eyeIcon(bool slashed)
{
    QPixmap pm(22, 22);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#607d8b"), 1.6));
    QPainterPath path;
    path.moveTo(2, 11);
    path.quadTo(11, 2, 20, 11);
    path.quadTo(11, 20, 2, 11);
    p.drawPath(path);
    p.setBrush(QColor("#607d8b"));
    p.drawEllipse(QPointF(11, 11), 3.2, 3.2);
    if (slashed) {
        p.setPen(QPen(QColor("#607d8b"), 1.8));
        p.drawLine(4, 18, 18, 4);
    }
    return QIcon(pm);
}

} // namespace

LoginDialog::LoginDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("FireStation Manager - Connexion");
    setWindowIcon(QIcon(":/employee/images/logo.png"));
    setFixedSize(1080, 640);
    setStyleSheet(
        "QDialog { background:white; }"
        "QLabel { background:transparent; color:#37474f; }"
        "QLineEdit { background:#f3f4f6; border:1px solid #d9dde1; border-radius:8px; padding:0 12px;"
        "            font-size:14px; color:#263238; min-height:44px; }"
        "QLineEdit:focus { border:1px solid #c8102e; background:white; }"
        "#btnLogin { background:qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #c8102e,stop:1 #a30d24);"
        "            color:white; border:none; border-radius:8px; font-size:15px; font-weight:bold; min-height:48px; }"
        "#btnLogin:hover { background:#b30e29; }"
        "#btnLogin:disabled { background:#c9a0a8; }"
        "#btnFace { background:white; color:#a30d24; border:1px solid #c8102e; border-radius:8px;"
        "           font-size:14px; font-weight:bold; min-height:44px; }"
        "#btnFace:hover { background:#fdecee; }");

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    root->addWidget(new SidePanel);

    auto *right = new QWidget;
    auto *v = new QVBoxLayout(right);
    v->setContentsMargins(70, 70, 70, 28);
    v->setSpacing(0);

    auto *title = new QLabel("Connexion");
    title->setStyleSheet("font-size:32px; font-weight:bold; color:#1b2535;");
    v->addWidget(title);
    auto *sub = new QLabel("Accédez à l'espace de gestion de la caserne.");
    sub->setStyleSheet("font-size:13px; color:#6b7b8c;");
    v->addWidget(sub);
    v->addSpacing(30);

    auto *lu = new QLabel("Nom d'utilisateur");
    lu->setStyleSheet("font-size:13px; font-weight:bold; color:#2b3645;");
    v->addWidget(lu);
    v->addSpacing(6);
    m_user_edit = new QLineEdit;
    m_user_edit->setPlaceholderText("Ex. : prenom.nom");
    v->addWidget(m_user_edit);
    v->addSpacing(18);

    auto *lp = new QLabel("Mot de passe");
    lp->setStyleSheet("font-size:13px; font-weight:bold; color:#2b3645;");
    v->addWidget(lp);
    v->addSpacing(6);
    m_pass_edit = new QLineEdit;
    m_pass_edit->setEchoMode(QLineEdit::Password);
    m_pass_edit->setPlaceholderText("Code Face ID");
    m_eye = m_pass_edit->addAction(eyeIcon(true), QLineEdit::TrailingPosition);
    connect(m_eye, &QAction::triggered, this, &LoginDialog::toggleEye);
    v->addWidget(m_pass_edit);

    m_error = new QLabel;
    m_error->setWordWrap(true);
    m_error->setStyleSheet("font-size:12px; font-weight:bold; color:#c62828;");
    m_error->setMinimumHeight(34);
    m_error->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    v->addWidget(m_error);

    m_btnLogin = new QPushButton("Se connecter");
    m_btnLogin->setObjectName("btnLogin");
    m_btnLogin->setCursor(Qt::PointingHandCursor);
    m_btnLogin->setDefault(true);
    v->addWidget(m_btnLogin);
    v->addSpacing(12);

    auto *ou = new QLabel("ou");
    ou->setAlignment(Qt::AlignCenter);
    ou->setStyleSheet("font-size:12px; color:#90a4ae;");
    v->addWidget(ou);
    v->addSpacing(12);

    m_btnFace = new QPushButton("📷  Se connecter avec Face ID");
    m_btnFace->setObjectName("btnFace");
    m_btnFace->setCursor(Qt::PointingHandCursor);
    v->addWidget(m_btnFace);

    v->addStretch();
    auto *foot = new QLabel("Fire Station · Caserne Centrale · Tunis");
    foot->setAlignment(Qt::AlignCenter);
    foot->setStyleSheet("font-size:12px; color:#9aa5b1;");
    v->addWidget(foot);

    root->addWidget(right, 1);

    m_lockTimer = new QTimer(this);
    m_lockTimer->setSingleShot(true);
    m_lockTimer->setInterval(30000);
    connect(m_lockTimer, &QTimer::timeout, this, [this] {
        m_fails = 0;
        m_btnLogin->setEnabled(true);
        m_btnFace->setEnabled(true);
        m_error->clear();
    });

    connect(m_btnLogin, &QPushButton::clicked, this, &LoginDialog::onLogin);
    connect(m_btnFace, &QPushButton::clicked, this, &LoginDialog::onFaceLogin);
    connect(m_user_edit, &QLineEdit::returnPressed, m_pass_edit, qOverload<>(&QWidget::setFocus));
    connect(m_pass_edit, &QLineEdit::returnPressed, this, &LoginDialog::onLogin);
    connect(m_user_edit, &QLineEdit::textChanged, this, [this] { m_error->clear(); });
    connect(m_pass_edit, &QLineEdit::textChanged, this, [this] { m_error->clear(); });

    m_user_edit->setFocus();
}

void LoginDialog::toggleEye()
{
    const bool hidden = m_pass_edit->echoMode() == QLineEdit::Password;
    m_pass_edit->setEchoMode(hidden ? QLineEdit::Normal : QLineEdit::Password);
    m_eye->setIcon(eyeIcon(!hidden));
}

void LoginDialog::showError(const QString &msg)
{
    m_error->setText("⚠ " + msg);
}

void LoginDialog::registerFailure()
{
    if (++m_fails >= 5) {
        m_btnLogin->setEnabled(false);
        m_btnFace->setEnabled(false);
        showError("Trop de tentatives. Réessayez dans 30 secondes.");
        m_lockTimer->start();
    }
}

void LoginDialog::onLogin()
{
    if (!m_btnLogin->isEnabled()) return;
    Employe e;
    if (!Employe::authentifier(m_user_edit->text(), m_pass_edit->text(), e)) {
        showError(Employe::derniereErreur());
        registerFailure();
        return;
    }
    m_user = e;
    accept();
}

void LoginDialog::onFaceLogin()
{
    if (!m_btnFace->isEnabled()) return;
    FaceCaptureDialog dlg("Connexion Face ID",
                          "Placez votre visage dans l'ovale puis cliquez sur « Scanner le visage ».", this);
    if (dlg.exec() != QDialog::Accepted)
        return;

    Employe e;
    double score = 0.0;
    const QString capture = dlg.loginTemplates().isEmpty() ? dlg.faceTemplate() : dlg.loginTemplates();
    // si un nom d'utilisateur est saisi : verification 1:1 ; sinon recherche parmi tous les visages
    if (!Employe::identifierParVisage(capture, m_user_edit->text(), e, score)) {
        showError(Employe::derniereErreur());
        registerFailure();
        return;
    }
    m_user = e;
    accept();
}

