#include "intervention.h"

#include <QDebug>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QMap>
#include <QtMath>
#include <QVariant>

namespace {

QString g_erreur;

// Traduit les erreurs Oracle les plus fréquentes (l'erreur ORA-02292 est gardée telle quelle :
// l'interface la reconnaît pour expliquer pourquoi une suppression est impossible).
QString messageLisible(const QString &brut)
{
    if (brut.contains("ORA-02291"))
        return QObject::tr("La zone choisie n'existe pas (ou plus) dans la base de données.");
    if (brut.contains("ORA-12899"))
        return QObject::tr("Une valeur saisie est trop longue pour la base de données.");
    if (brut.contains("ORA-01400"))
        return QObject::tr("Un champ obligatoire est vide.");
    return brut;
}

bool executer(QSqlQuery &q)
{
    if (!q.exec()) {
        qDebug() << "Erreur SQL :" << q.lastError().text();
        g_erreur = messageLisible(q.lastError().text());
        return false;
    }
    g_erreur.clear();
    return true;
}

// Nom de ville sans accents / majuscules / tirets (« Gabès » == « gabes », « Aïn Draham » == « ain draham »)
QString normaliserLieu(const QString &s)
{
    QString d = s.normalized(QString::NormalizationForm_D);
    QString r;
    for (int i = 0; i < d.size(); ++i) {
        const QChar c = d.at(i);
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        r += (c.isLetterOrNumber() ? c.toLower() : QChar(' '));
    }
    r = r.simplified();
    static const QStringList articles = QStringList() << "el" << "la" << "le" << "les" << "l";
    const int sp = r.indexOf(' ');
    if (sp > 0 && articles.contains(r.left(sp)) && r.mid(sp + 1).size() >= 3)
        r = r.mid(sp + 1);                             // l'article au début ne compte pas
    return r;
}

// ---- Statut : la base impose ses valeurs (contrainte CK_INTERV_STATUT, ex. « en attente » en minuscules).
// On les lit dans la contrainte ; à l'écriture on convertit vers la forme de la base,
// à la lecture on revient à la forme de l'application (« En attente »).
QStringList g_statutsBase;
bool g_statutsBaseCharges = false;

void chargerStatutsBase()
{
    g_statutsBaseCharges = true;
    g_statutsBase.clear();
    QSqlQuery q;
    if (q.exec("SELECT SEARCH_CONDITION FROM USER_CONSTRAINTS WHERE CONSTRAINT_NAME = 'CK_INTERV_STATUT'") && q.next()) {
        const QString cond = q.value(0).toString();
        static const QRegularExpression valeur("'([^']*)'");
        QRegularExpressionMatchIterator it = valeur.globalMatch(cond);
        while (it.hasNext())
            g_statutsBase << it.next().captured(1);
    }
}

// Clé de comparaison des statuts : sans accents, minuscules, et sans « e » final
// (« Terminée », « terminee », « termine », « TERMINE » -> « termin »)
QString cleStatut(const QString &s)
{
    QStringList mots = normaliserLieu(s).split(' ', Qt::SkipEmptyParts);
    for (QString &m : mots)
        while (m.size() > 3 && (m.endsWith('e') || m.endsWith('s')))
            m.chop(1);
    return mots.join(' ');
}

QString statutVersBase(const QString &s)
{
    if (!g_statutsBaseCharges)
        chargerStatutsBase();
    const QString cle = cleStatut(s);
    // 1) valeur autorisée par la contrainte CK_INTERV_STATUT de la base
    for (int i = 0; i < g_statutsBase.size(); ++i)
        if (cleStatut(g_statutsBase[i]) == cle)
            return g_statutsBase[i];
    // 2) sinon, l'écriture déjà utilisée dans la table (ex. « termine »)
    QSqlQuery q;
    if (q.exec("SELECT DISTINCT STATUT FROM INTERVENTION WHERE STATUT IS NOT NULL"))
        while (q.next()) {
            const QString v = q.value(0).toString();
            if (cleStatut(v) == cle)
                return v;
        }
    return s.toLower();                               // par défaut : minuscules, comme les lignes existantes
}

QString statutDepuisBase(const QString &s)
{
    const QString cle = cleStatut(s);
    const QStringList l = Intervention::statuts();
    for (int i = 0; i < l.size(); ++i)
        if (cleStatut(l[i]) == cle)
            return l[i];
    return s;
}

QMap<QString, QVector<int> > g_lieux;      // nom normalisé -> zones possibles
bool g_lieuxCharges = false;

const char *FORMAT_DATE_SQL = "yyyy-MM-dd";
const char *FORMAT_HEURE    = "HH:mm";

} // namespace

Intervention::Intervention()
    : m_id(0), m_date(QDate::currentDate()), m_heure(QTime::currentTime()), m_idZone(0)
{
}

Intervention::Intervention(int id, const QString &type, const QString &adresse,
                           const QDate &date, const QTime &heure,
                           const QString &gravite, const QString &statut, int idZone)
    : m_id(id), m_type(type), m_adresse(adresse), m_date(date), m_heure(heure),
    m_gravite(gravite), m_statut(statut), m_idZone(idZone)
{
}

QString Intervention::derniereErreur()
{
    return g_erreur;
}

QStringList Intervention::types()
{
    return QStringList() << "Incendie" << "Accident de la route" << "Secours à personne"
                         << "Fuite de gaz" << "Inondation";
}

QStringList Intervention::gravites()
{
    return QStringList() << "Faible" << "Moyenne" << "Élevée" << "Critique";
}

int Intervention::pointsType(const QString &type)
{
    // Inspiré des niveaux de priorité des protocoles d'appel (MPDS : Delta pour feu / accident de la route,
    // Bravo pour fuite de gaz extérieure) : le danger immédiat pour les personnes pèse le plus.
    if (type == "Incendie")             return 60;
    if (type == "Accident de la route") return 50;
    if (type == "Secours à personne")   return 45;
    if (type == "Fuite de gaz")         return 40;
    if (type == "Inondation")           return 35;
    return 30;                                          // type inconnu (ancienne valeur en base)
}

int Intervention::pointsZone(const QString &risque)
{
    const QString r = risque.trimmed().toLower();
    if (r.contains("lev")) return 20;                   // Eleve / Élevé
    if (r.contains("moy")) return 10;
    return 0;
}

int Intervention::scoreGravite(const QString &type, const QString &risqueZone)
{
    return qMin(100, pointsType(type) + pointsZone(risqueZone));
}

QString Intervention::graviteDepuisScore(int score)
{
    if (score >= 70) return "Critique";
    if (score >= 55) return "Élevée";
    if (score >= 45) return "Moyenne";
    return "Faible";
}

QString Intervention::detailGravite(const QString &type, const QString &risqueZone)
{
    const int score = scoreGravite(type, risqueZone);
    return QObject::tr("type %1 pts + zone à risque %2 pts = %3 → %4")
        .arg(pointsType(type)).arg(pointsZone(risqueZone))
        .arg(score).arg(graviteDepuisScore(score));
}

QStringList Intervention::statuts()
{
    return QStringList() << "En cours" << "En attente" << "Terminée";
}


// ------------------------------------------------------- Contrôle de saisie
// Type : lettres (accents compris), espaces, apostrophe et tiret ; 3 à 40 caractères.
QString Intervention::erreurType(const QString &type)
{
    const QString t = type.simplified();
    if (t.isEmpty())
        return QObject::tr("Le type est obligatoire.");
    if (t.size() < 3)
        return QObject::tr("Le type doit contenir au moins 3 caractères.");
    if (t.size() > 40)
        return QObject::tr("Le type ne doit pas dépasser 40 caractères.");
    static const QRegularExpression ok("^\\p{L}[\\p{L} '\u2019-]*$");
    if (!ok.match(t).hasMatch())
        return QObject::tr("Le type ne doit contenir que des lettres (pas de chiffres ni de symboles).");
    return QString();
}

// Adresse : format « [numéro] type de voie + nom [, ville] »
//   ex. « 12 Rue de la Liberté, Tunis », « Avenue Habib Bourguiba », « Rue 8 Mars 1934, Tunis »
// - 8 à 100 caractères, lettres/chiffres et , . ' - / seulement
// - numéro optionnel (1 à 4 chiffres + bis/ter/quater/A-D), placé au début
// - un type de voie obligatoire (rue, avenue, boulevard, route, cité, place...)
// - un nom de voie d'au moins 3 lettres (les particules de, du, la, el... ne comptent pas) ;
//   le nom peut contenir un nombre (« Avenue du 14 Janvier », « Rue 9 Avril »)
// - ville optionnelle après une virgule (lettres uniquement, 3 caractères minimum)
QString Intervention::erreurAdresse(const QString &adresse)
{
    const QString a = adresse.simplified();
    if (a.isEmpty())
        return QObject::tr("L'adresse est obligatoire.");
    if (a.size() < 8)
        return QObject::tr("Adresse trop courte (ex. : 12 Rue de la Liberté, Sousse).");
    if (a.size() > 100)
        return QObject::tr("L'adresse est trop longue (100 caractères maximum).");
    static const QRegularExpression caracteres("^[\\p{L}0-9][\\p{L}0-9 ,.'\\x{2019}/-]*$");
    if (!caracteres.match(a).hasMatch())
        return QObject::tr("Caractères non autorisés (lettres, chiffres, espace , . ' - / seulement).");
    static const QRegularExpression repete("(.)\\1{3,}");
    if (repete.match(a).hasMatch())
        return QObject::tr("Adresse invalide (caractère répété trop de fois).");

    // partie avant la virgule = voie ; après = ville
    const QStringList parties = a.split(',');
    if (parties.size() > 2)
        return QObject::tr("Une seule virgule autorisée : « voie, ville ».");
    const QString voie = parties[0].trimmed();
    if (parties.size() == 2) {
        const QString ville = parties[1].trimmed();
        static const QRegularExpression villeOk("^\\p{L}[\\p{L} '\\x{2019}-]{2,}$");
        if (!villeOk.match(ville).hasMatch())
            return QObject::tr("Ville invalide (lettres uniquement, 3 caractères minimum).");
    }

    static const QRegularExpression format(
        "^(?:\\d{1,4}\\s?(?:bis|ter|quater|[a-d])?[ -]*)?"                                  // numéro (optionnel)
        "(?:rue|ruelle|r|avenue|ave|av|boulevard|bd|bld|route|rte|impasse|place|cit[eé]|"
        "passage|all[eé]e|chemin|r[eé]sidence|r[eé]s|quartier|lotissement|lot|zone|hay|centre)"
        "\\.?\\s+(.+)$",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    const QRegularExpressionMatch m = format.match(voie);
    if (!m.hasMatch())
        return QObject::tr("Format attendu : [numéro] type de voie + nom (ex. : 12 Rue de la Liberté, Tunis).");

    // nom de la voie : au moins 3 lettres hors particules
    QString nom = m.captured(1);
    static const QRegularExpression particules(
        "(^|\\s)(?:de|du|des|d['\\x{2019}]?|la|le|les|el|l['\\x{2019}]?)(?=\\s|$)",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    nom.remove(particules);
    int lettres = 0;
    for (int i = 0; i < nom.size(); ++i)
        if (nom.at(i).isLetter())
            ++lettres;
    if (lettres < 3)
        return QObject::tr("Le nom de la voie est trop court ou manquant (ex. : 12 Rue de la Liberté, Tunis).");
    return QString();
}

// Date/heure : pas avant 2026 (le futur est autorisé : statut « En cours »).
QString Intervention::erreurDateHeure(const QDate &date, const QTime &heure)
{
    if (!date.isValid() || !heure.isValid())
        return QObject::tr("Date ou heure invalide.");
    if (date < dateMinimale())
        return QObject::tr("La date doit être à partir du %1.").arg(dateMinimale().toString("dd/MM/yyyy"));
    return QString();
}

QString Intervention::erreurGravite(const QString &gravite)
{
    if (!gravites().contains(gravite))
        return QObject::tr("Choisissez une gravité dans la liste.");
    return QString();
}

QString Intervention::erreurStatut(const QString &statut)
{
    if (!statuts().contains(statut))
        return QObject::tr("Choisissez un statut dans la liste.");
    return QString();
}

QStringList Intervention::erreurs() const
{
    QStringList l;
    const QString e1 = erreurType(m_type);
    const QString e2 = erreurAdresse(m_adresse);
    const QString e3 = erreurDateHeure(m_date, m_heure);
    const QString e4 = erreurGravite(m_gravite);
    const QString e5 = erreurStatut(m_statut);
    if (!e1.isEmpty()) l << e1;
    if (!e2.isEmpty()) l << e2;
    if (!e3.isEmpty()) l << e3;
    if (!e4.isEmpty()) l << e4;
    if (!e5.isEmpty()) l << e5;
    if (e3.isEmpty() && e5.isEmpty() && estPassee(m_date) && m_statut != "Terminée")
        l << QObject::tr("Une intervention dont la date est passée doit avoir le statut « Terminée ».");
    if (e3.isEmpty() && e5.isEmpty() && estFuture(m_date) && m_statut != "En cours")
        l << QObject::tr("Une intervention dont la date est dans le futur doit avoir le statut « En cours ».");
    if (m_idZone <= 0) l << QObject::tr("Choisissez une zone (ou écrivez la ville dans l'adresse, ex. 15 Rue X, Ariana).");
    const QVector<int> zAdr = zonesDepuisAdresse(m_adresse);
    if (!zAdr.isEmpty() && m_idZone > 0 && !zAdr.contains(m_idZone))
        l << QObject::tr("La zone choisie ne correspond pas à la ville de l'adresse.");
    return l;
}

// Une autre intervention identique existe-t-elle déjà ? (évite les doublons : double clic, ressaisie...)
int Intervention::idDoublon() const
{
    QSqlQuery q;
    q.prepare("SELECT ID_INTERVENTION FROM INTERVENTION "
              "WHERE UPPER(TYPE) = UPPER(:t) AND UPPER(ADRESSE) = UPPER(:a) "
              "AND TRUNC(DATE_HEURE) = TO_DATE(:d, 'YYYY-MM-DD') AND HEURE = :h "
              "AND ID_INTERVENTION <> :id");
    q.bindValue(":t", m_type.simplified());
    q.bindValue(":a", m_adresse.simplified());
    q.bindValue(":d", m_date.toString(FORMAT_DATE_SQL));
    q.bindValue(":h", m_heure.toString(FORMAT_HEURE));
    q.bindValue(":id", m_id);
    if (!executer(q) || !q.next())
        return 0;
    return q.value(0).toInt();
}

// Clôture automatique : date dépassée => statut « Terminée »
bool Intervention::cloturerPassees()
{
    QSqlQuery q;
    q.prepare("UPDATE INTERVENTION SET STATUT = :t "
              "WHERE TRUNC(DATE_HEURE) < TRUNC(SYSDATE) AND (STATUT IS NULL OR STATUT <> :t2)");
    q.bindValue(":t", statutVersBase("Terminée"));
    q.bindValue(":t2", statutVersBase("Terminée"));
    return executer(q);
}

// ---------------------------------------------------------------- CREATE
// L'identifiant est généré par Oracle (séquence + trigger), on ne l'envoie pas.
bool Intervention::ajouter()
{
    const QStringList err = erreurs();
    if (!err.isEmpty()) {
        g_erreur = err.join("\n");
        return false;
    }
    m_type = m_type.simplified();
    m_adresse = m_adresse.simplified();
    QSqlQuery qid;                                    // nouvel identifiant (ID_INTERVENTION est obligatoire)
    int nouvelId = 1;
    if (qid.exec("SELECT NVL(MAX(ID_INTERVENTION), 0) + 1 FROM INTERVENTION") && qid.next())
        nouvelId = qid.value(0).toInt();
    QSqlQuery q;
    if (!q.prepare("INSERT INTO INTERVENTION "
                   "(ID_INTERVENTION, TYPE, ADRESSE, DATE_HEURE, HEURE, GRAVITE, STATUT, ID_ZONE) "
                   "VALUES (?, ?, ?, TO_DATE(?, 'YYYY-MM-DD'), ?, ?, ?, ?)")) {
        g_erreur = q.lastError().text();
        return false;
    }
    q.addBindValue(nouvelId);
    q.addBindValue(m_type);
    q.addBindValue(m_adresse);
    q.addBindValue(m_date.toString(FORMAT_DATE_SQL));
    q.addBindValue(m_heure.toString(FORMAT_HEURE));
    q.addBindValue(m_gravite);
    q.addBindValue(statutVersBase(m_statut));
    q.addBindValue(m_idZone);
    if (!executer(q))
        return false;
    m_id = nouvelId;
    return true;
}

// ---------------------------------------------------------------- UPDATE
bool Intervention::demarrerSiEnAttente(int id)
{
    QSqlQuery q;
    q.prepare("UPDATE INTERVENTION SET STATUT = :nouveau WHERE ID_INTERVENTION = :id AND UPPER(STATUT) = UPPER(:ancien)");
    q.bindValue(":nouveau", statutVersBase("En cours"));
    q.bindValue(":id", id);
    q.bindValue(":ancien", statutVersBase("En attente"));
    return executer(q);
}

bool Intervention::lireStatut(int id, QString *statut)
{
    QSqlQuery q;
    q.prepare("SELECT STATUT FROM INTERVENTION WHERE ID_INTERVENTION = :id");
    q.bindValue(":id", id);
    if (!executer(q))
        return false;                       // erreur Oracle (message dans derniereErreur())
    if (!q.next()) {
        g_erreur.clear();                   // l'intervention n'existe pas
        return false;
    }
    if (statut)
        *statut = statutDepuisBase(q.value(0).toString());   // « termine » -> « Terminée »
    return true;
}

bool Intervention::marquerDepart(int id)
{
    QSqlQuery q;
    q.prepare("UPDATE INTERVENTION SET STATUT = :t WHERE ID_INTERVENTION = :id AND STATUT = :c");
    q.bindValue(":t", statutVersBase("Terminée"));
    q.bindValue(":id", id);
    q.bindValue(":c", statutVersBase("En cours"));
    if (!executer(q))
        return false;
    if (q.numRowsAffected() != 1) {
        g_erreur = QObject::tr("le statut n'est plus « En cours » (départ déjà enregistré ?)");
        return false;
    }
    return true;
}

bool Intervention::terminer(int id)
{
    QSqlQuery q;
    q.prepare("UPDATE INTERVENTION SET STATUT = :t WHERE ID_INTERVENTION = :id");
    q.bindValue(":t", statutVersBase("Terminée"));
    q.bindValue(":id", id);
    return executer(q);
}

bool Intervention::modifier()
{
    const QStringList err = erreurs();
    if (!err.isEmpty()) {
        g_erreur = err.join("\n");
        return false;
    }
    m_type = m_type.simplified();
    m_adresse = m_adresse.simplified();
    QSqlQuery q;
    q.prepare("UPDATE INTERVENTION SET "
              "TYPE = :t, ADRESSE = :a, "
              "DATE_HEURE = TO_DATE(:d, 'YYYY-MM-DD'), HEURE = :h, "
              "GRAVITE = :g, STATUT = :s, ID_ZONE = :z "
              "WHERE ID_INTERVENTION = :id");
    q.bindValue(":t", m_type);
    q.bindValue(":a", m_adresse);
    q.bindValue(":d", m_date.toString(FORMAT_DATE_SQL));
    q.bindValue(":h", m_heure.toString(FORMAT_HEURE));
    q.bindValue(":g", m_gravite);
    q.bindValue(":s", statutVersBase(m_statut));
    q.bindValue(":z", m_idZone);
    q.bindValue(":id", m_id);
    if (!executer(q))
        return false;
    if (q.numRowsAffected() == 0) {
        g_erreur = "Intervention introuvable.";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- DELETE
bool Intervention::supprimer(int id)
{
    QSqlQuery q;
    q.prepare("DELETE FROM INTERVENTION WHERE ID_INTERVENTION = :id");
    q.bindValue(":id", id);
    if (!executer(q))
        return false;
    if (q.numRowsAffected() == 0) {
        g_erreur = "Intervention introuvable.";
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- READ
QVector<Intervention> Intervention::afficher(const QString &gravite,
                                             const QString &statut,
                                             const QString &recherche)
{
    QString sql =
        "SELECT ID_INTERVENTION, TYPE, ADRESSE, "
        "TO_CHAR(DATE_HEURE, 'YYYY-MM-DD'), HEURE, GRAVITE, STATUT, ID_ZONE "
        "FROM INTERVENTION";

    QStringList conditions;
    if (!gravite.isEmpty())
        conditions << "GRAVITE = :g";
    if (!statut.isEmpty())
        conditions << "STATUT = :s";
    const QString r = recherche.trimmed();
    if (!r.isEmpty())
        conditions << "(UPPER(TYPE) LIKE UPPER(:r1) ESCAPE '\\' "
                      "OR UPPER(ADRESSE) LIKE UPPER(:r2) ESCAPE '\\' "
                      "OR TO_CHAR(ID_INTERVENTION) LIKE :r3 ESCAPE '\\')";
    if (!conditions.isEmpty())
        sql += " WHERE " + conditions.join(" AND ");
    sql += " ORDER BY ID_INTERVENTION";

    QSqlQuery q;
    q.prepare(sql);
    if (!gravite.isEmpty())
        q.bindValue(":g", gravite);
    if (!statut.isEmpty())
        q.bindValue(":s", statutVersBase(statut));
    if (!r.isEmpty()) {
        // % et _ tapés par l'utilisateur sont cherchés tels quels (pas comme jokers SQL)
        QString texte = r;
        texte.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
        const QString motif = "%" + texte + "%";
        q.bindValue(":r1", motif);
        q.bindValue(":r2", motif);
        q.bindValue(":r3", motif);
    }

    QVector<Intervention> liste;
    if (!executer(q))
        return liste;

    while (q.next()) {
        liste.push_back(Intervention(
            q.value(0).toInt(),
            q.value(1).toString(),
            q.value(2).toString(),
            QDate::fromString(q.value(3).toString(), FORMAT_DATE_SQL),
            QTime::fromString(q.value(4).toString(), FORMAT_HEURE),
            q.value(5).toString(),
            statutDepuisBase(q.value(6).toString()),
            q.value(7).toInt()));
    }
    return liste;
}

// ---------------------------------------------------------------- Zones
QVector<QPair<int, QString> > Intervention::zones()
{
    QVector<QPair<int, QString> > liste;
    QSqlQuery q;
    q.prepare("SELECT ID_ZONE, NOM FROM ZONE_COUVERTURE ORDER BY ID_ZONE");
    if (!executer(q))
        return liste;
    while (q.next())
        liste.push_back(qMakePair(q.value(0).toInt(), q.value(1).toString()));
    return liste;
}

// ---------------------------------------------------------------- Adresse -> Zone
void Intervention::rechargerLocalites()
{
    g_lieux.clear();
    auto ajouter = [](const QString &nom, int idZone) {
        QVector<int> &v = g_lieux[normaliserLieu(nom)];
        if (!v.contains(idZone))
            v.push_back(idZone);
    };
    QSqlQuery q;
    q.prepare("SELECT NOM, ID_ZONE FROM ZONE_COUVERTURE");
    if (q.exec())
        while (q.next())
            ajouter(q.value(0).toString(), q.value(1).toInt());
    QSqlQuery q2;                                     // table LOCALITE absente : on reste sur les noms de zones
    q2.prepare("SELECT NOM, ID_ZONE FROM LOCALITE");
    if (q2.exec())
        while (q2.next())
            ajouter(q2.value(0).toString(), q2.value(1).toInt());
    else
        qDebug() << "LOCALITE :" << q2.lastError().text();
    g_lieuxCharges = true;
}

// La ville est la partie après la virgule : « 12 Rue de la Liberté, Sousse » -> zone de Sousse.
// Sans ville (ou ville inconnue) : liste vide, la zone se choisit alors à la main.
// Ville présente dans plusieurs zones : plusieurs ids, l'utilisateur choisit parmi eux.
QVector<int> Intervention::zonesDepuisAdresse(const QString &adresse)
{
    if (!g_lieuxCharges)
        rechargerLocalites();
    const int v = adresse.indexOf(',');
    // avec virgule : la ville est après la virgule ; sans virgule : on cherche une ville connue dans toute l'adresse
    const QString ville = normaliserLieu(v < 0 ? adresse : adresse.mid(v + 1));
    if (ville.isEmpty())
        return QVector<int>();
    if (g_lieux.contains(ville))
        return g_lieux.value(ville);
    // ex. « Sousse Sahloul » : on prend le plus long nom connu contenu dans le texte (mots entiers)
    const QString texte = " " + ville + " ";
    QString meilleur;
    for (QMap<QString, QVector<int> >::const_iterator it = g_lieux.constBegin(); it != g_lieux.constEnd(); ++it)
        if (it.key().size() >= 4 && it.key().size() > meilleur.size() && texte.contains(" " + it.key() + " "))
            meilleur = it.key();
    return meilleur.isEmpty() ? QVector<int>() : g_lieux.value(meilleur);
}

// Temps moyen d'intervention de chaque zone (colonne TEMPS_INTERVENTION, 10 min si non renseigné)
QMap<int, QString> Intervention::risquesZones()
{
    QMap<int, QString> risques;
    QSqlQuery q;
    q.prepare("SELECT ID_ZONE, NIVEAU_RISQUE FROM ZONE_COUVERTURE");
    if (!executer(q))
        return risques;
    while (q.next())
        risques.insert(q.value(0).toInt(), q.value(1).toString());
    return risques;
}

QMap<int, QPointF> Intervention::coordonneesZones()
{
    QMap<int, QPointF> c;
    QSqlQuery q;
    q.prepare("SELECT ID_ZONE, LONGITUDE, LATITUDE FROM ZONE_COUVERTURE WHERE LATITUDE IS NOT NULL AND LONGITUDE IS NOT NULL");
    if (!q.exec())                                    // colonnes absentes : exécutez sql/zones_tunisie.sql
        return c;
    while (q.next())
        c.insert(q.value(0).toInt(), QPointF(q.value(1).toDouble(), q.value(2).toDouble()));
    return c;
}

int Intervention::trajetEntreZones(int de, int vers, const QMap<int, int> &temps, const QMap<int, QPointF> &coords)
{
    const int base = temps.value(vers, 10);
    if (de <= 0)
        return base;                                   // départ de la caserne
    if (de == vers)
        return 3;                                      // on reste dans la même zone
    if (!coords.contains(de) || !coords.contains(vers))
        return base;
    const QPointF a = coords.value(de), b = coords.value(vers);
    const double r = 6371.0, rad = M_PI / 180.0;
    const double dLat = (b.y() - a.y()) * rad, dLon = (b.x() - a.x()) * rad;
    const double h = qSin(dLat / 2) * qSin(dLat / 2)
                     + qCos(a.y() * rad) * qCos(b.y() * rad) * qSin(dLon / 2) * qSin(dLon / 2);
    const double km = 2 * r * qAsin(qSqrt(h));
    return qMax(base, int(km * 1.25 / 90.0 * 60.0 + 0.5));
}

QMap<int, int> Intervention::tempsZones()
{
    QMap<int, int> temps;
    QSqlQuery q;
    q.prepare("SELECT ID_ZONE, COALESCE(TEMPS_INTERVENTION, 10) FROM ZONE_COUVERTURE");
    if (!executer(q))
        return temps;
    while (q.next())
        temps.insert(q.value(0).toInt(), q.value(1).toInt());
    return temps;
}

