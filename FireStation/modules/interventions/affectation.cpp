#include "affectation.h"
#include "vehicule.h"   // Vehicule::table() : VEHICULE ou VEHICULES selon la base commune

#include <QDate>
#include <QDebug>
#include <QObject>
#include <QMap>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QVariant>
#include <algorithm>

namespace {

QString g_erreur;

bool executer(QSqlQuery &q)
{
    if (!q.exec()) {
        g_erreur = q.lastError().text();
        qDebug() << "Erreur SQL (affectation) :" << g_erreur;
        return false;
    }
    g_erreur.clear();
    return true;
}

// minuscules sans accents : « Écharpe » -> « echarpe » (pour comparer des libellés saisis librement)
QString norm(const QString &s)
{
    const QString d = s.normalized(QString::NormalizationForm_D);
    QString r;
    for (int i = 0; i < d.size(); ++i)
        if (d.at(i).category() != QChar::Mark_NonSpacing)
            r += d.at(i);
    return r.toLower();
}

bool contientUn(const QString &texte, const QStringList &mots)
{
    const QString t = norm(texte);
    for (int i = 0; i < mots.size(); ++i)
        if (t.contains(mots[i]))
            return true;
    return false;
}

// Mots-clés cherchés dans les libellés de la base (TYPE / MODELE des véhicules, SPECIALITE des
// employés, CATEGORIE des équipements) pour chaque type d'intervention.
struct Regle {
    QStringList vehPrincipal;   // véhicule principal
    QStringList vehSecours;     // 2e véhicule (renfort / secours à personne)
    QStringList specialites;    // spécialités d'employé recherchées
    QStringList equipements;    // catégories d'équipement nécessaires (une par mot-clé)
};

Regle regleDuType(const QString &type)
{
    Regle r;
    if (type == "Incendie") {
        r.vehPrincipal << "incendie" << "fpt" << "citerne" << "pompier" << "echelle" << "camion";
        r.vehSecours   << "ambulance" << "vsav" << "secours";
        r.specialites  << "incendie" << "feu" << "sapeur" << "pompier";
        r.equipements  << "extincteur" << "lance" << "tuyau" << "respirat" << "casque" << "echelle" << "hache";
    } else if (type == "Accident de la route") {
        r.vehPrincipal << "secours routier" << "vsr" << "desincarc" << "ambulance" << "secours";
        r.vehSecours   << "incendie" << "fpt" << "camion";
        r.specialites  << "routier" << "desincarc" << "secours" << "ambulancier" << "paramedic";
        r.equipements  << "desincarc" << "civiere" << "brancard" << "trousse" << "defibrillateur" << "collier" << "cone";
    } else if (type == "Secours à personne") {
        r.vehPrincipal << "ambulance" << "vsav" << "sanitaire" << "secours";
        r.vehSecours   << "ambulance" << "secours";
        r.specialites  << "secours" << "ambulancier" << "infirmier" << "medic" << "paramedic";
        r.equipements  << "defibrillateur" << "oxygene" << "brancard" << "civiere" << "trousse" << "bouteille";
    } else if (type == "Fuite de gaz") {
        r.vehPrincipal << "incendie" << "fpt" << "technique" << "intervention" << "camion";
        r.vehSecours   << "ambulance" << "secours";
        r.specialites  << "gaz" << "technique" << "risque" << "incendie";
        r.equipements  << "detecteur" << "gaz" << "respirat" << "masque" << "combinaison" << "extincteur";
    } else if (type == "Inondation") {
        r.vehPrincipal << "pompe" << "tout" << "citerne" << "utilitaire" << "intervention" << "camion";
        r.vehSecours   << "ambulance" << "secours";
        r.specialites  << "sauvetage" << "plong" << "nautique" << "pompage" << "secours";
        r.equipements  << "motopompe" << "pompe" << "bateau" << "gilet" << "corde" << "tuyau";
    } else {
        r.vehPrincipal << "camion" << "intervention" << "secours";
        r.vehSecours   << "ambulance";
        r.specialites  << "secours" << "incendie";
        r.equipements  << "trousse" << "extincteur";
    }
    return r;
}

// Besoins estimés d'après la gravité : Faible, Moyenne, Élevée, Critique
int nbVehicules(const QString &g)   { return g == "Critique" ? 3 : g == "Élevée" ? 2 : 1; }
int nbEmployes(const QString &g)    { return g == "Critique" ? 8 : g == "Élevée" ? 6 : g == "Moyenne" ? 4 : 3; }
int nbEquipements(const QString &g) { return g == "Critique" ? 5 : g == "Élevée" ? 4 : g == "Moyenne" ? 3 : 2; }

// Plus le rang est petit, plus le grade est élevé (grade inconnu : milieu de l'échelle)
int rangGrade(const QString &grade)
{
    static const char *ordre[] = { "colonel", "commandant", "capitaine", "lieutenant",
                                   "adjudant", "sergent", "caporal", "sapeur", "agent" };
    const QString g = norm(grade);
    for (int i = 0; i < 9; ++i)
        if (g.contains(ordre[i]))
            return i;
    return 5;
}

int rangGravite(const QString &g)
{
    if (g == "Critique") return 4;
    if (g == "Élevée")   return 3;
    if (g == "Moyenne")  return 2;
    return 1;
}

// Table des interventions : INTERVENTION (utilisée par tout le module) ; INTERVENTIONS seulement
// si elle n'existe pas. Le statut terminé est comparé sans accent ni majuscule (« termine »,
// « Terminée »...) : LOWER(I.STATUT) NOT LIKE 'termin%'.
QString tableInterventions()
{
    static QString choisi;
    if (!choisi.isEmpty())
        return choisi;
    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME = 'INTERVENTION'");
    choisi = (q.exec() && q.next() && q.value(0).toInt() > 0) ? QStringLiteral("INTERVENTION")
                                                              : QStringLiteral("INTERVENTIONS");
    return choisi;
}

QString sqlI(QString sql)
{
    sql.replace(QLatin1String("INTERVENTIONS I"), tableInterventions() + QLatin1String(" I"));
    if (tableInterventions() == QLatin1String("INTERVENTION"))      // la date y est dans DATE_HEURE
        sql.replace(QLatin1String("I.DATE_INTERVENTION"), QLatin1String("I.DATE_HEURE"));
    return sql;
}

// Ressource occupée par une AUTRE intervention non terminée (sert au plan B : on ne l'affecte pas
// automatiquement, on la propose seulement si cette autre intervention est moins grave).
QSet<QString> chaines(const QString &sql, int idIntervention)
{
    QSet<QString> s;
    QSqlQuery q;
    q.prepare(sqlI(sql));
    q.bindValue(":id", idIntervention);
    if (executer(q))
        while (q.next())
            s.insert(q.value(0).toString());
    return s;
}


// Table des employés de la base commune : EMPLOYES (script SafeStation, NOM_PRENOM) ou EMPLOYE
// (module Employés, NOM + PRENOM). On utilise celle qui existe, et si les deux existent celle qui
// contient le plus d'employés.
struct SchemaEmploye {
    QString table;
    bool    nomComplet = true;     // true : colonne NOM_PRENOM ; false : NOM + PRENOM
    // expression SQL du nom complet, préfixée par l'alias de table si besoin (« E. »)
    QString nom(const QString &alias = QString()) const {
        const QString p = alias.isEmpty() ? QString() : alias + ".";
        return nomComplet ? p + "NOM_PRENOM" : "(" + p + "NOM || ' ' || " + p + "PRENOM)";
    }
};

SchemaEmploye schemaEmploye()
{
    static SchemaEmploye choisi;
    static QString pourConnexion;
    const QSqlDatabase db = QSqlDatabase::database();
    const QString cle = db.databaseName() + QLatin1Char('|') + db.userName();
    if (!choisi.table.isEmpty() && pourConnexion == cle)
        return choisi;

    auto colonne = [](const QString &table, const QString &col) {
        QSqlQuery q;
        q.prepare("SELECT COUNT(*) FROM USER_TAB_COLUMNS WHERE TABLE_NAME = :t AND COLUMN_NAME = :c");
        q.bindValue(":t", table);
        q.bindValue(":c", col);
        return q.exec() && q.next() && q.value(0).toInt() > 0;
    };
    const QString candidats[2] = { "EMPLOYES", "EMPLOYE" };
    int meilleur = -1;
    SchemaEmploye res;
    for (int i = 0; i < 2; ++i) {
        const bool ok = (i == 0) ? colonne(candidats[i], "NOM_PRENOM")
                                 : (colonne(candidats[i], "NOM") && colonne(candidats[i], "PRENOM"));
        if (!ok || !colonne(candidats[i], "ID_EMPLOYE"))
            continue;
        QSqlQuery q;
        const int n = (q.exec("SELECT COUNT(*) FROM " + candidats[i]) && q.next()) ? q.value(0).toInt() : 0;
        if (n > meilleur) { meilleur = n; res.table = candidats[i]; res.nomComplet = (i == 0); }
    }
    if (res.table.isEmpty()) { res.table = "EMPLOYES"; res.nomComplet = true; }   // comportement d'origine
    qDebug() << "Affectation : table employés utilisée =" << res.table;
    choisi = res;
    pourConnexion = cle;
    return choisi;
}

// Crée les tables de liaison si elles n'existent pas encore dans le schéma (ORA-00942 sinon) :
//   PARTICIPER_UTILISER : employé + véhicule affectés à une intervention
//   NECESSITER          : équipement affecté à une intervention
// Le DDL Oracle valide la transaction : à appeler AVANT db.transaction().
void assurerTablesLiaison()
{
    static QString pourConnexion;
    const QSqlDatabase db = QSqlDatabase::database();
    const QString cle = db.databaseName() + QLatin1Char('|') + db.userName();
    if (pourConnexion == cle)
        return;
    auto existe = [](const QString &table) {
        QSqlQuery q;
        q.prepare("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME = :t");
        q.bindValue(":t", table);
        return q.exec() && q.next() && q.value(0).toInt() > 0;
    };
    QSqlQuery q;
    if (!existe("PARTICIPER_UTILISER")) {
        if (!q.exec("CREATE TABLE PARTICIPER_UTILISER ("
                    "ID_EMPLOYE NUMBER NOT NULL, IMMATRICULATION VARCHAR2(20), ID_INTERVENTION NUMBER NOT NULL, "
                    "CONSTRAINT PK_PARTICIPER_UTILISER PRIMARY KEY (ID_INTERVENTION, ID_EMPLOYE))"))
            qWarning() << "Affectation : PARTICIPER_UTILISER non créée :" << q.lastError().text();
    }
    if (!existe("NECESSITER")) {
        if (!q.exec("CREATE TABLE NECESSITER ("
                    "ID_EQUIPEMENT NUMBER NOT NULL, ID_INTERVENTION NUMBER NOT NULL, "
                    "CONSTRAINT PK_NECESSITER PRIMARY KEY (ID_INTERVENTION, ID_EQUIPEMENT))"))
            qWarning() << "Affectation : NECESSITER non créée :" << q.lastError().text();
    }
    pourConnexion = cle;
}

} // namespace

QString Affectation::derniereErreur()
{
    return g_erreur;
}

// Nombre de {employés, véhicules, équipements} déjà liés à l'intervention
QVector<int> Affectation::compter(int idIntervention)
{
    QVector<int> n(3, 0);
    const char *sql[3] = {
        "SELECT COUNT(*) FROM PARTICIPER_UTILISER WHERE ID_INTERVENTION = :id",
        "SELECT COUNT(DISTINCT IMMATRICULATION) FROM PARTICIPER_UTILISER WHERE ID_INTERVENTION = :id",
        "SELECT COUNT(*) FROM NECESSITER WHERE ID_INTERVENTION = :id" };
    for (int i = 0; i < 3; ++i) {
        QSqlQuery q;
        q.prepare(sql[i]);
        q.bindValue(":id", idIntervention);
        if (executer(q) && q.next())
            n[i] = q.value(0).toInt();
    }
    return n;
}

namespace {
// Employé engagé dans une AUTRE intervention non terminée
struct Occupation { int idEmploye = 0; int idSource = 0; QString graviteSource; int rangSource = 0; int trajet = 0; };

QVector<Occupation> occupationsEmployes(const Intervention &it, QMap<int, int> &effectif)
{
    QVector<Occupation> r;
    const QMap<int, int> temps = Intervention::tempsZones();
    const QMap<int, QPointF> coords = Intervention::coordonneesZones();
    QSqlQuery q;
    q.prepare(sqlI("SELECT PU.ID_EMPLOYE, I.ID_INTERVENTION, I.GRAVITE, I.ID_ZONE FROM PARTICIPER_UTILISER PU "
              "JOIN INTERVENTIONS I ON I.ID_INTERVENTION = PU.ID_INTERVENTION "
              "WHERE PU.ID_INTERVENTION <> :id AND (I.STATUT IS NULL OR LOWER(I.STATUT) NOT LIKE 'termin%')"));
    q.bindValue(":id", it.getId());
    if (!executer(q))
        return r;
    while (q.next()) {
        Occupation o;
        o.idEmploye = q.value(0).toInt();
        o.idSource = q.value(1).toInt();
        o.graviteSource = q.value(2).toString();
        o.rangSource = rangGravite(o.graviteSource);
        const int zs = q.value(3).toInt();
        o.trajet = (zs > 0 && it.getIdZone() > 0) ? Intervention::trajetEntreZones(zs, it.getIdZone(), temps, coords) : 0;
        ++effectif[o.idSource];
        r.push_back(o);
    }
    return r;
}

// Pourquoi on ne peut PAS rappeler cet employé ; chaîne vide = rappel possible
QString raisonNonRappelable(const Occupation &o, int rgIntervention)
{
    if (o.rangSource >= rgIntervention)
        return QObject::tr("occupé – intervention n° %1 de gravité %2 (égale ou supérieure : on ne la dégarnit pas)")
            .arg(o.idSource).arg(o.graviteSource);
    if (o.trajet >= Intervention::TRAJET_LOIN)
        return QObject::tr("occupé – intervention n° %1 trop éloignée (%2 min de trajet)").arg(o.idSource).arg(o.trajet);
    return QString();
}
} // namespace

QVector<ChoixEmploye> Affectation::employesPourChoix(const Intervention &it)
{
    QVector<ChoixEmploye> r;
    QMap<int, int> effectif;
    const QVector<Occupation> occ = occupationsEmployes(it, effectif);
    QMap<int, Occupation> parEmploye;
    for (int i = 0; i < occ.size(); ++i)
        if (!parEmploye.contains(occ[i].idEmploye))
            parEmploye.insert(occ[i].idEmploye, occ[i]);
    const int rg = rangGravite(it.getGravite());
    QSqlQuery q;
    { const SchemaEmploye se = schemaEmploye();
        q.prepare(QString("SELECT ID_EMPLOYE, %1, GRADE, SPECIALITE FROM %2 ORDER BY %1").arg(se.nom(), se.table)); }
    if (executer(q)) {
        while (q.next()) {
            ChoixEmploye c;
            c.id = q.value(0).toInt();
            c.nom = q.value(1).toString();
            c.grade = q.value(2).toString();
            c.specialite = q.value(3).toString();
            if (!parEmploye.contains(c.id)) {
                c.etat = 0;
                c.statut = QObject::tr("Libre");
            } else {
                const Occupation o = parEmploye.value(c.id);
                const QString raison = raisonNonRappelable(o, rg);
                if (raison.isEmpty()) {
                    c.etat = 1;
                    c.statut = QObject::tr("Occupé – intervention n° %1 (gravité %2) : rappel possible, à confirmer")
                                   .arg(o.idSource).arg(o.graviteSource);
                } else {
                    c.etat = 2;
                    c.statut = raison.left(1).toUpper() + raison.mid(1);
                }
            }
            r.push_back(c);
        }
    }
    std::stable_sort(r.begin(), r.end(), [](const ChoixEmploye &a, const ChoixEmploye &b) { return a.etat < b.etat; });
    return r;
}

PropositionAffectation Affectation::proposer(const Intervention &it, const QVector<int> *imposes)
{
    assurerTablesLiaison();
    PropositionAffectation p;
    const Regle regle = regleDuType(it.getType());
    p.besoinVehicules = nbVehicules(it.getGravite());
    p.besoinEmployes = nbEmployes(it.getGravite());
    p.besoinEquipements = nbEquipements(it.getGravite());

    // Ressources déjà prises par une AUTRE intervention non terminée
    const QString occVeh = "SELECT DISTINCT PU.IMMATRICULATION FROM PARTICIPER_UTILISER PU "
                           "JOIN INTERVENTIONS I ON I.ID_INTERVENTION = PU.ID_INTERVENTION "
                           "WHERE PU.ID_INTERVENTION <> :id AND (I.STATUT IS NULL OR LOWER(I.STATUT) NOT LIKE 'termin%')";
    const QString occEmp = "SELECT DISTINCT PU.ID_EMPLOYE FROM PARTICIPER_UTILISER PU "
                           "JOIN INTERVENTIONS I ON I.ID_INTERVENTION = PU.ID_INTERVENTION "
                           "WHERE PU.ID_INTERVENTION <> :id AND (I.STATUT IS NULL OR LOWER(I.STATUT) NOT LIKE 'termin%')";
    const QSet<QString> vehOccupes = chaines(occVeh, it.getId());
    const QSet<QString> empOccupes = chaines(occEmp, it.getId());

    // ------------------------------------------------------------ véhicules
    QVector<PropositionAffectation::Vehicule> libres;
    int totalVehicules = 0, totalEmployes = 0;        // lignes présentes en base (0 = table vide ou absente)
    {
        QSqlQuery q;
        q.prepare(QString("SELECT IMMATRICULATION, TYPE, MODELE, ETAT FROM %1 ORDER BY KILOMETRAGE, IMMATRICULATION").arg(Vehicule::table()));
        if (executer(q)) {
            static const QStringList horsService = QStringList() << "panne" << "maintenance" << "hors"
                                                                 << "reparation" << "indisponible" << "accident";
            while (q.next()) {
                PropositionAffectation::Vehicule v;
                v.immat = q.value(0).toString();
                v.type = q.value(1).toString();
                v.modele = q.value(2).toString();
                v.etat = q.value(3).toString();
                ++totalVehicules;
                if (vehOccupes.contains(v.immat) || contientUn(v.etat, horsService))
                    continue;
                libres.push_back(v);
            }
        }
    }
    auto correspond = [](const PropositionAffectation::Vehicule &v, const QStringList &mots) {
        return contientUn(v.type + " " + v.modele, mots);
    };
    auto dejaChoisi = [&p](const QString &immat) {
        for (int i = 0; i < p.vehicules.size(); ++i)
            if (p.vehicules[i].immat == immat) return true;
        return false;
    };
    p.vehiculesLibresAvant = libres.size();
    bool generique = false;
    for (int i = 0; i < libres.size() && p.vehicules.isEmpty(); ++i)          // 1) véhicule principal
        if (correspond(libres[i], regle.vehPrincipal)) p.vehicules.push_back(libres[i]);
    if (p.vehicules.isEmpty() && !libres.isEmpty()) {                         //    sinon : n'importe lequel
        p.vehicules.push_back(libres[0]);
        generique = true;
    }
    if (p.besoinVehicules >= 2) {                                             // 2) véhicule de secours / renfort
        for (int i = 0; i < libres.size() && p.vehicules.size() < 2; ++i)
            if (!dejaChoisi(libres[i].immat) && correspond(libres[i], regle.vehSecours))
                p.vehicules.push_back(libres[i]);
    }
    for (int pass = 0; pass < 2; ++pass)                                      // 3) compléter : principaux puis autres
        for (int i = 0; i < libres.size() && p.vehicules.size() < p.besoinVehicules; ++i)
            if (!dejaChoisi(libres[i].immat) && (pass == 1 || correspond(libres[i], regle.vehPrincipal)))
                p.vehicules.push_back(libres[i]);
    // Score de pertinence : principal 100, renfort / secours 75, remplaçant 40
    for (int i = 0; i < p.vehicules.size(); ++i) {
        PropositionAffectation::Vehicule &v = p.vehicules[i];
        if (correspond(v, regle.vehPrincipal))      { v.score = 100; }
        else if (correspond(v, regle.vehSecours))   { v.score = 75; v.note = QObject::tr("renfort / secours"); }
        else                                        { v.score = 40; v.note = QObject::tr("remplaçant"); }
    }
    // ---- véhicules insuffisants : on RAPPELLE un véhicule AVEC son équipage d'une intervention STRICTEMENT moins
    //      grave et proche ; l'autre intervention garde au moins 1 véhicule et 2 employés (pas en choix manuel)
    QVector<PropositionAffectation::Employe> equipagesRappeles;
    if (!imposes && p.vehicules.size() < p.besoinVehicules) {
        struct Eq { QString immat, type, modele; int idSource = 0; QString grav; int rang = 0; int trajet = 0;
                    QVector<PropositionAffectation::Employe> equipage; };
        QMap<QString, Eq> equipes;                     // « source|immat » -> équipe
        QMap<int, QSet<QString> > vehParSource;
        QMap<int, QSet<int> > empParSource;
        const QMap<int, int> tempsV = Intervention::tempsZones();
        const QMap<int, QPointF> coordsV = Intervention::coordonneesZones();
        static const QStringList horsServiceV = QStringList() << "panne" << "maintenance" << "hors"
                                                              << "reparation" << "indisponible" << "accident";
        QSqlQuery qv;
        qv.prepare(sqlI(QString("SELECT PU.IMMATRICULATION, V.TYPE, V.MODELE, V.ETAT, I.ID_INTERVENTION, I.GRAVITE, I.ID_ZONE, "
                   "PU.ID_EMPLOYE, %2, E.GRADE, E.SPECIALITE "
                   "FROM PARTICIPER_UTILISER PU "
                   "JOIN INTERVENTIONS I ON I.ID_INTERVENTION = PU.ID_INTERVENTION "
                   "JOIN %1 V ON V.IMMATRICULATION = PU.IMMATRICULATION "
                   "JOIN %3 E ON E.ID_EMPLOYE = PU.ID_EMPLOYE "
                   "WHERE PU.ID_INTERVENTION <> :id AND (I.STATUT IS NULL OR LOWER(I.STATUT) NOT LIKE 'termin%')")
                   .arg(Vehicule::table(), schemaEmploye().nom("E"), schemaEmploye().table)));
        qv.bindValue(":id", it.getId());
        if (executer(qv)) {
            while (qv.next()) {
                const int src = qv.value(4).toInt();
                const QString immat = qv.value(0).toString();
                const QString cle = QString::number(src) + "|" + immat;
                Eq &e = equipes[cle];
                if (e.immat.isEmpty()) {
                    e.immat = immat;
                    e.type = qv.value(1).toString();
                    e.modele = qv.value(2).toString();
                    e.idSource = src;
                    e.grav = qv.value(5).toString();
                    e.rang = rangGravite(e.grav);
                    const int zs = qv.value(6).toInt();
                    e.trajet = (zs > 0 && it.getIdZone() > 0) ? Intervention::trajetEntreZones(zs, it.getIdZone(), tempsV, coordsV) : 0;
                    if (contientUn(qv.value(3).toString(), horsServiceV))
                        e.rang = 99;                   // véhicule en panne : jamais rappelé
                }
                PropositionAffectation::Employe emp;
                emp.id = qv.value(7).toInt();
                emp.nom = qv.value(8).toString();
                emp.grade = qv.value(9).toString();
                emp.specialite = qv.value(10).toString();
                emp.chef = false;
                emp.score = 50;
                emp.rappelDe = src;
                e.equipage.push_back(emp);
                vehParSource[src].insert(immat);
                empParSource[src].insert(emp.id);
            }
        }
        QVector<Eq> candidats;
        const int rgV = rangGravite(it.getGravite());
        for (QMap<QString, Eq>::const_iterator i = equipes.constBegin(); i != equipes.constEnd(); ++i)
            if (i.value().rang < rgV && (i.value().trajet < Intervention::TRAJET_LOIN))
                candidats.push_back(i.value());
        std::stable_sort(candidats.begin(), candidats.end(), [](const Eq &a, const Eq &b) {
            if (a.rang != b.rang) return a.rang < b.rang;
            return a.trajet < b.trajet;
        });
        for (int i = 0; i < candidats.size() && p.vehicules.size() < p.besoinVehicules; ++i) {
            const Eq &e = candidats[i];
            if (vehParSource.value(e.idSource).size() < 2)
                continue;                              // l'autre intervention doit garder un véhicule
            if (empParSource.value(e.idSource).size() - e.equipage.size() < 2)
                continue;                              // ... et 2 employés au moins
            vehParSource[e.idSource].remove(e.immat);
            for (int k = 0; k < e.equipage.size(); ++k)
                empParSource[e.idSource].remove(e.equipage[k].id);
            PropositionAffectation::Vehicule v;
            v.immat = e.immat; v.type = e.type; v.modele = e.modele; v.etat = QObject::tr("Occupé");
            v.score = 40;
            v.note = QObject::tr("rappelé de l'intervention n° %1").arg(e.idSource);
            p.vehicules.push_back(v);
            PropositionAffectation::RappelVehicule rv;
            rv.immat = e.immat; rv.type = e.type; rv.idSource = e.idSource; rv.graviteSource = e.grav;
            for (int k = 0; k < e.equipage.size(); ++k) {
                rv.equipage << e.equipage[k].nom;
                equipagesRappeles.push_back(e.equipage[k]);
                PropositionAffectation::Rappel r;
                r.idEmploye = e.equipage[k].id;
                r.nom = e.equipage[k].nom;
                r.idSource = e.idSource;
                r.graviteSource = e.grav;
                p.rappels.push_back(r);
            }
            p.rappelsVehicules.push_back(rv);
        }
    }

    if (p.vehicules.isEmpty() && totalVehicules == 0)
        p.avertissements << QObject::tr("Aucun véhicule trouvé dans la base (table %1) : ajoutez des véhicules avec le module Véhicules.")
                                    .arg(Vehicule::table()) + (g_erreur.isEmpty() ? QString() : " " + g_erreur);
    else if (p.vehicules.isEmpty())
        p.avertissements << QObject::tr("Aucun véhicule disponible (tous sont en intervention, en panne ou en maintenance).");
    else if (generique)
        p.planB << QObject::tr("aucun véhicule adapté à « %1 » n'est libre : %2 (%3) est proposé à la place, "
                               "car c'est le véhicule libre le moins kilométré.")
                       .arg(it.getType(), p.vehicules[0].immat, p.vehicules[0].type);

    // ------------------------------------------------------------ employés
    struct Candidat { PropositionAffectation::Employe e; int score; };
    QVector<Candidat> candidats;
    QMap<int, PropositionAffectation::Employe> tousEmp;      // tous les employés, libres ou non
    QSet<int> idsLibres;
    QMap<int, int> charges;          // employé -> nombre de missions sur les 7 derniers jours
    {
        QSqlQuery qc;
        qc.prepare(sqlI("SELECT PU.ID_EMPLOYE, COUNT(DISTINCT PU.ID_INTERVENTION) FROM PARTICIPER_UTILISER PU "
                   "JOIN INTERVENTIONS I ON I.ID_INTERVENTION = PU.ID_INTERVENTION "
                   "WHERE PU.ID_INTERVENTION <> :id AND I.DATE_INTERVENTION >= TRUNC(SYSDATE) - 7 "
                   "GROUP BY PU.ID_EMPLOYE"));
        qc.bindValue(":id", it.getId());
        if (executer(qc))
            while (qc.next())
                charges.insert(qc.value(0).toInt(), qc.value(1).toInt());
    }
    {
        QSqlQuery q;
        { const SchemaEmploye se = schemaEmploye();
        q.prepare(QString("SELECT ID_EMPLOYE, %1, GRADE, SPECIALITE FROM %2 ORDER BY ID_EMPLOYE").arg(se.nom(), se.table)); }
        if (executer(q)) {
            while (q.next()) {
                ++totalEmployes;
                Candidat c;
                c.e.id = q.value(0).toInt();
                c.e.nom = q.value(1).toString();
                c.e.grade = q.value(2).toString();
                c.e.specialite = q.value(3).toString();
                c.e.chef = false;
                // score 0..100 = spécialité adaptée (55) + grade (25) + repos récent (20)
                c.e.charge = charges.value(c.e.id, 0);
                const int pSpec  = contientUn(c.e.specialite, regle.specialites) ? 55 : 0;
                const int pGrade = (8 - rangGrade(c.e.grade)) * 25 / 8;
                const int pRepos = 20 - 5 * qMin(4, c.e.charge);
                c.e.score = pSpec + pGrade + pRepos;
                c.score = c.e.score;
                tousEmp.insert(c.e.id, c.e);
                if (empOccupes.contains(QString::number(c.e.id)))
                    continue;
                idsLibres.insert(c.e.id);
                candidats.push_back(c);
            }
        }
    }
    p.employesLibresAvant = candidats.size();
    // Équipe équilibrée : on prend le meilleur score, avec un petit bonus (+8) pour une spécialité
    // pas encore présente dans l'équipe (mélange des compétences).
    QVector<PropositionAffectation::Employe> choisis = equipagesRappeles;   // équipages des véhicules rappelés
    QSet<QString> specialitesVues;
    for (int i = 0; i < choisis.size(); ++i)
        specialitesVues.insert(norm(choisis[i].specialite));
    if (imposes)                                       // choix manuel : les employés LIBRES demandés
        for (int k = 0; k < imposes->size(); ++k)
            if (idsLibres.contains(imposes->at(k)))
                choisis.push_back(tousEmp.value(imposes->at(k)));
    while (!imposes && choisis.size() < p.besoinEmployes && !candidats.isEmpty()) {
        int meilleur = 0, meilleurScore = -1;
        for (int i = 0; i < candidats.size(); ++i) {
            const int sc = candidats[i].score + (specialitesVues.contains(norm(candidats[i].e.specialite)) ? 0 : 8);
            if (sc > meilleurScore) { meilleurScore = sc; meilleur = i; }
        }
        specialitesVues.insert(norm(candidats[meilleur].e.specialite));
        choisis.push_back(candidats[meilleur].e);
        candidats.remove(meilleur);
    }
    // ---- employés engagés ailleurs : rappel possible seulement depuis une intervention STRICTEMENT moins grave,
    //      à moins de TRAJET_LOIN minutes, en laissant au moins 2 employés dans l'intervention d'origine
    const int rg = rangGravite(it.getGravite());
    QMap<int, QString> refus;                          // employé occupé -> pourquoi on ne peut pas le prendre
    if (imposes || choisis.size() < p.besoinEmployes) {
        QMap<int, int> effectif;
        QVector<Occupation> rappelables;
        const QVector<Occupation> occ = occupationsEmployes(it, effectif);
        QSet<int> dejaRappeles;                        // équipages déjà pris avec leur véhicule
        for (int i = 0; i < p.rappels.size(); ++i) {
            dejaRappeles.insert(p.rappels[i].idEmploye);
            --effectif[p.rappels[i].idSource];
        }
        for (int i = 0; i < occ.size(); ++i) {
            if (dejaRappeles.contains(occ[i].idEmploye))
                continue;
            const QString raison = raisonNonRappelable(occ[i], rg);
            if (raison.isEmpty()) rappelables.push_back(occ[i]);
            else refus.insert(occ[i].idEmploye, raison);
        }
        auto prendre = [&](const Occupation &o) {
            if (effectif.value(o.idSource) <= 2) {
                refus.insert(o.idEmploye, QObject::tr("l'intervention n° %1 n'aurait plus que 2 employés").arg(o.idSource));
                return;
            }
            --effectif[o.idSource];
            PropositionAffectation::Employe e = tousEmp.value(o.idEmploye);
            e.score = qMax(0, e.score - 15);           // -15 : il faut le retirer d'ailleurs
            e.rappelDe = o.idSource;
            choisis.push_back(e);
            PropositionAffectation::Rappel r;
            r.idEmploye = o.idEmploye;
            r.nom = e.nom;
            r.idSource = o.idSource;
            r.graviteSource = o.graviteSource;
            p.rappels.push_back(r);
        };
        if (!imposes) {
            // d'abord l'intervention la MOINS grave, puis la plus PROCHE, puis les moins gradés (les chefs restent en place)
            std::stable_sort(rappelables.begin(), rappelables.end(), [&tousEmp](const Occupation &a, const Occupation &b) {
                if (a.rangSource != b.rangSource) return a.rangSource < b.rangSource;
                if (a.trajet != b.trajet) return a.trajet < b.trajet;
                return rangGrade(tousEmp.value(a.idEmploye).grade) > rangGrade(tousEmp.value(b.idEmploye).grade);
            });
            for (int i = 0; i < rappelables.size() && choisis.size() < p.besoinEmployes; ++i)
                prendre(rappelables[i]);
        } else {
            for (int k = 0; k < imposes->size(); ++k)
                for (int i = 0; i < rappelables.size(); ++i)
                    if (rappelables[i].idEmploye == imposes->at(k)) { prendre(rappelables[i]); break; }
        }
    }
    if (imposes) {                                     // choix manuel : dire pourquoi un employé demandé n'est pas retenu
        QSet<int> pris;
        for (int i = 0; i < choisis.size(); ++i)
            pris.insert(choisis[i].id);
        for (int k = 0; k < imposes->size(); ++k)
            if (!pris.contains(imposes->at(k)))
                p.avertissements << QObject::tr("%1 n'a pas été retenu : %2.")
                                        .arg(tousEmp.value(imposes->at(k)).nom, refus.value(imposes->at(k), QObject::tr("indisponible")));
    }

    if (choisis.isEmpty() && totalEmployes == 0)
        p.avertissements << QObject::tr("Aucun employé trouvé dans la base (table %1) : ajoutez des employés avec le module Employés.")
                                    .arg(schemaEmploye().table) + (g_erreur.isEmpty() ? QString() : " " + g_erreur);
    else if (choisis.isEmpty() && imposes)
        p.avertissements << QObject::tr("Aucun employé retenu dans votre sélection.");
    else if (choisis.isEmpty())
        p.avertissements << QObject::tr("Aucun employé disponible (tous participent déjà à une intervention non terminée).");

    // un véhicule sans équipage ne peut pas être enregistré (PARTICIPER_UTILISER lie employé + véhicule)
    p.manqueEmployes = qMax(0, p.besoinEmployes - choisis.size());          // après tous les rappels possibles
    p.manqueVehicules = qMax(0, p.besoinVehicules - p.vehicules.size());
    // équipage minimal : 2 personnes par véhicule (chef d'équipe + équipier). Moins de 2 employés : pas d'envoi.
    if (choisis.size() < 2) {
        if (!choisis.isEmpty())
            p.avertissements << QObject::tr("Effectif minimal non atteint : il faut au moins 2 employés (chef d'équipe + équipier) "
                                            "pour un véhicule, un seul employé est retenu.");
        p.vehicules.clear();
        p.rappels.clear();
    }
    while (p.vehicules.size() > 1 && p.vehicules.size() * 2 > choisis.size())
        p.vehicules.removeLast();
    for (int i = p.rappelsVehicules.size() - 1; i >= 0; --i) {       // véhicule rappelé puis abandonné : on l'oublie
        bool garde = false;
        for (int v = 0; v < p.vehicules.size(); ++v)
            if (p.vehicules[v].immat == p.rappelsVehicules[i].immat) garde = true;
        if (!garde) p.rappelsVehicules.removeAt(i);
    }
    if (!p.vehicules.isEmpty()) {
        // chefs d'équipe = les plus hauts gradés (un par véhicule), les autres sont répartis à tour de rôle
        std::stable_sort(choisis.begin(), choisis.end(),
                         [](const PropositionAffectation::Employe &a, const PropositionAffectation::Employe &b) {
                             return rangGrade(a.grade) < rangGrade(b.grade);
                         });
        for (int i = 0; i < choisis.size(); ++i) {
            choisis[i].immat = p.vehicules[i % p.vehicules.size()].immat;
            choisis[i].chef = (i < p.vehicules.size());
        }
        std::stable_sort(choisis.begin(), choisis.end(),
                         [](const PropositionAffectation::Employe &a, const PropositionAffectation::Employe &b) {
                             if (a.immat != b.immat) return a.immat < b.immat;
                             if (a.chef != b.chef) return a.chef;
                             return a.nom < b.nom;
                         });
        p.employes = choisis;
        {
            QSet<QString> specs, grades;
            int totalCharge = 0;
            for (int i = 0; i < choisis.size(); ++i) {
                specs.insert(norm(choisis[i].specialite));
                grades.insert(norm(choisis[i].grade));
                totalCharge += choisis[i].charge;
            }
            p.equilibre = QObject::tr("équipe de %1 : %2 spécialité(s), %3 grade(s), %4 mission(s) récente(s) au total (7 j)")
                              .arg(choisis.size()).arg(specs.size()).arg(grades.size()).arg(totalCharge);
        }
        if (p.employes.size() < p.besoinEmployes)
            p.avertissements << QObject::tr("Effectif insuffisant : %1 employé(s) disponible(s) pour %2 nécessaire(s).")
                                    .arg(p.employes.size()).arg(p.besoinEmployes);
        if (p.vehicules.size() < p.besoinVehicules)
            p.avertissements << QObject::tr("Véhicules insuffisants : %1 proposé(s) pour %2 nécessaire(s).")
                                    .arg(p.vehicules.size()).arg(p.besoinVehicules);
    }

    // ------------------------------------------------------------ équipements
    QMap<int, int> utilisations;     // équipement -> nombre d'interventions non terminées qui l'utilisent
    {
        QSqlQuery q;
        q.prepare(sqlI("SELECT N.ID_EQUIPEMENT, COUNT(*) FROM NECESSITER N JOIN INTERVENTIONS I "
                  "ON I.ID_INTERVENTION = N.ID_INTERVENTION "
                  "WHERE N.ID_INTERVENTION <> :id AND (I.STATUT IS NULL OR LOWER(I.STATUT) NOT LIKE 'termin%') GROUP BY N.ID_EQUIPEMENT"));
        q.bindValue(":id", it.getId());
        if (executer(q))
            while (q.next())
                utilisations.insert(q.value(0).toInt(), q.value(1).toInt());
    }
    QSet<QString> vehChoisis;
    for (int i = 0; i < p.vehicules.size(); ++i)
        vehChoisis.insert(p.vehicules[i].immat);

    if (!p.vehicules.isEmpty()) {
        static const QStringList mauvaisEtat = QStringList() << "hors" << "defect" << "mauvais" << "perim"
                                                             << "casse" << "reparation";
        QVector<PropositionAffectation::Equipement> libresEq;
        int totalEquipements = 0;
        QString erreurEquipements;
        QSqlQuery q;
        q.prepare("SELECT ID_EQUIPEMENT, CATEGORIE, QUANTITE, ETAT, TO_CHAR(DATE_PEREMPTION, 'YYYY-MM-DD'), IMMATRICULATION "
                  "FROM EQUIPEMENTS ORDER BY ID_EQUIPEMENT");
        if (!executer(q))
            erreurEquipements = g_erreur;                  // table absente ou colonnes différentes
        else {
            while (q.next()) {
                ++totalEquipements;
                PropositionAffectation::Equipement e;
                e.id = q.value(0).toInt();
                e.categorie = q.value(1).toString();
                e.etat = q.value(3).toString();
                e.immat = q.value(5).toString();
                const QDate peremption = QDate::fromString(q.value(4).toString(), "yyyy-MM-dd");
                e.disponible = q.value(2).toInt() - utilisations.value(e.id, 0);
                if (e.disponible <= 0 || contientUn(e.etat, mauvaisEtat))
                    continue;
                if (peremption.isValid() && peremption <= QDate::currentDate())
                    continue;                                          // périmé
                if (!e.immat.isEmpty() && !vehChoisis.contains(e.immat))
                    continue;                                          // rangé dans un véhicule non affecté
                libresEq.push_back(e);
            }
        }
        // privilégie le matériel déjà embarqué dans un véhicule affecté
        std::stable_sort(libresEq.begin(), libresEq.end(),
                         [](const PropositionAffectation::Equipement &a, const PropositionAffectation::Equipement &b) {
                             return !a.immat.isEmpty() && b.immat.isEmpty();
                         });
        QSet<int> pris;
        QStringList manquants;                                            // mots-clés sans équipement trouvé
        for (int k = 0; k < regle.equipements.size() && p.equipements.size() < p.besoinEquipements; ++k) {
            bool trouve = false;
            for (int i = 0; i < libresEq.size(); ++i) {
                if (pris.contains(libresEq[i].id) || !contientUn(libresEq[i].categorie, QStringList(regle.equipements[k])))
                    continue;
                pris.insert(libresEq[i].id);
                libresEq[i].score = libresEq[i].immat.isEmpty() ? 85 : 100;   // embarqué = prêt à partir
                p.equipements.push_back(libresEq[i]);
                trouve = true;
                break;
            }
            if (!trouve)
                manquants << regle.equipements[k];
        }
        // Plan B : un équipement d'une autre famille d'usage, sinon un équipement polyvalent
        for (int m = 0; m < manquants.size() && p.equipements.size() < p.besoinEquipements; ++m) {
            int choix = -1;
            bool memeUsage = false;
            for (int i = 0; i < libresEq.size() && choix < 0; ++i)
                if (!pris.contains(libresEq[i].id) && contientUn(libresEq[i].categorie, regle.equipements)) {
                    choix = i; memeUsage = true;
                }
            for (int i = 0; i < libresEq.size() && choix < 0; ++i)
                if (!pris.contains(libresEq[i].id))
                    choix = i;
            if (choix < 0)
                break;
            pris.insert(libresEq[choix].id);
            libresEq[choix].score = memeUsage ? 60 : 35;
            libresEq[choix].note = QObject::tr("remplaçant");
            p.equipements.push_back(libresEq[choix]);
            p.planB << QObject::tr("aucun équipement « %1 » disponible : « %2 » est proposé à la place (%3).")
                           .arg(manquants[m], libresEq[choix].categorie,
                                memeUsage ? QObject::tr("même famille d'usage, libre et en bon état")
                                          : QObject::tr("équipement polyvalent, libre et en bon état"));
        }
        if (p.equipements.isEmpty() && !erreurEquipements.isEmpty())
            p.avertissements << QObject::tr("Impossible de lire la table EQUIPEMENTS (colonnes attendues : ID_EQUIPEMENT, CATEGORIE, "
                                            "QUANTITE, ETAT, DATE_PEREMPTION, IMMATRICULATION). Erreur Oracle : %1").arg(erreurEquipements);
        else if (p.equipements.isEmpty() && totalEquipements == 0)
            p.avertissements << QObject::tr("Aucun équipement dans la base : exécutez le script sql/equipements_demo.sql "
                                            "dans SQL Developer (ou ajoutez des équipements avec le module Équipements).");
        else if (p.equipements.isEmpty())
            p.avertissements << QObject::tr("Aucun équipement adapté n'est disponible (stock vide, périmé ou hors service).");
        else if (p.equipements.size() < p.besoinEquipements)
            p.avertissements << QObject::tr("Équipements insuffisants : %1 trouvé(s) pour %2 souhaité(s).")
                                    .arg(p.equipements.size()).arg(p.besoinEquipements);
    }
    // ------------------------------------------------------------ plan B : ressources à rappeler
    // Si l'effectif ou les véhicules manquent, on cite ceux retenus par une intervention MOINS grave.
    {
        QSet<QString> avecVehicule;                    // équipages déjà décrits avec leur véhicule
        for (int i = 0; i < p.rappelsVehicules.size(); ++i)
            for (int k = 0; k < p.rappelsVehicules[i].equipage.size(); ++k)
                avecVehicule.insert(p.rappelsVehicules[i].equipage[k]);
        QStringList l;
        for (int i = 0; i < p.rappels.size(); ++i)
            if (!avecVehicule.contains(p.rappels[i].nom))
                l << QObject::tr("%1 (intervention n° %2, gravité %3)").arg(p.rappels[i].nom).arg(p.rappels[i].idSource).arg(p.rappels[i].graviteSource);
        if (!l.isEmpty())
            p.planB << QObject::tr("%1 employé(s) rappelé(s) d'une intervention moins grave : %2. Ils seront retirés de leur intervention "
                                   "seulement si vous confirmez.").arg(l.size()).arg(l.join(", "));
    }
    if (!imposes && p.employes.size() < p.besoinEmployes)
        p.planB << QObject::tr("plus aucun employé ne peut être rappelé : les autres interventions sont de gravité égale ou supérieure, "
                               "trop éloignées (plus de %1 min), ou n'ont que 2 employés (minimum à laisser sur place).").arg(Intervention::TRAJET_LOIN);
    if (!p.rappelsVehicules.isEmpty()) {
        QStringList l;
        for (int i = 0; i < p.rappelsVehicules.size(); ++i) {
            const PropositionAffectation::RappelVehicule &rv = p.rappelsVehicules[i];
            l << QObject::tr("%1 (%2) avec %3, intervention n° %4 de gravité %5")
                     .arg(rv.immat, rv.type, rv.equipage.join(", ")).arg(rv.idSource).arg(rv.graviteSource);
        }
        p.planB << QObject::tr("%1 véhicule(s) rappelé(s) avec leur équipage d'une intervention moins grave : %2. "
                               "Ils seront retirés de leur intervention seulement si vous confirmez.")
                       .arg(p.rappelsVehicules.size()).arg(l.join(" ; "));
    }
    if (p.manqueVehicules > 0)
        p.planB << (imposes ? QObject::tr("il manque %1 véhicule(s).").arg(p.manqueVehicules)
                            : QObject::tr("il manque %1 véhicule(s) : aucun autre ne peut être rappelé (interventions de gravité égale "
                                          "ou supérieure, trop éloignées, ou qui n'auraient plus 1 véhicule et 2 employés).")
                                  .arg(p.manqueVehicules));

    // ------------------------------------------------------------ pertinence globale
    int somme = 0, nb = 0;
    for (int i = 0; i < p.vehicules.size(); ++i)   { somme += p.vehicules[i].score;   ++nb; }
    for (int i = 0; i < p.employes.size(); ++i)    { somme += p.employes[i].score;    ++nb; }
    for (int i = 0; i < p.equipements.size(); ++i) { somme += p.equipements[i].score; ++nb; }
    p.scoreGlobal = nb ? somme / nb : 0;
    return p;
}

QVector<RessourceDispo> Affectation::disponibilites()
{
    QVector<RessourceDispo> r;
    // clé de la ressource -> numéros des interventions NON terminées qui l'utilisent
    auto occupations = [](const QString &sql) {
        QMap<QString, QStringList> m;
        QSqlQuery q;
        q.prepare(sqlI(sql));
        if (executer(q)) {
            while (q.next()) {
                const QString cle = q.value(0).toString();
                const QString n = q.value(1).toString();
                if (!m[cle].contains(n))
                    m[cle] << n;
            }
        }
        return m;
    };
    const QString from = " FROM %1 X JOIN INTERVENTIONS I ON I.ID_INTERVENTION = X.ID_INTERVENTION "
                         "WHERE (I.STATUT IS NULL OR LOWER(I.STATUT) NOT LIKE 'termin%')";
    const QMap<QString, QStringList> empOcc = occupations("SELECT X.ID_EMPLOYE, X.ID_INTERVENTION" + from.arg("PARTICIPER_UTILISER"));
    const QMap<QString, QStringList> vehOcc = occupations("SELECT X.IMMATRICULATION, X.ID_INTERVENTION" + from.arg("PARTICIPER_UTILISER"));
    const QMap<QString, QStringList> eqOcc  = occupations("SELECT X.ID_EQUIPEMENT, X.ID_INTERVENTION" + from.arg("NECESSITER"));

    auto trier = [&r](int debut) {          // libres d'abord, dans la famille commençant à « debut »
        std::stable_sort(r.begin() + debut, r.end(), [](const RessourceDispo &a, const RessourceDispo &b) {
            return a.libre && !b.libre;
        });
    };
    auto occupe = [](const QStringList &l) {
        return QObject::tr("Occupé – intervention n° %1").arg(l.join(", "));
    };

    // ---- employés
    int debut = r.size();
    {
        QSqlQuery q;
        { const SchemaEmploye se = schemaEmploye();
        q.prepare(QString("SELECT ID_EMPLOYE, %1, GRADE, SPECIALITE FROM %2 ORDER BY %1").arg(se.nom(), se.table)); }
        if (executer(q)) {
            while (q.next()) {
                RessourceDispo d;
                d.genre = QObject::tr("Employé");
                d.designation = q.value(1).toString();
                d.detail = q.value(2).toString() + (q.value(3).toString().isEmpty() ? QString() : " · " + q.value(3).toString());
                const QString cle = q.value(0).toString();
                d.libre = !empOcc.contains(cle);
                d.statut = d.libre ? QObject::tr("Libre") : occupe(empOcc.value(cle));
                r.push_back(d);
            }
        }
    }
    trier(debut);

    // ---- véhicules
    debut = r.size();
    {
        static const QStringList horsService = QStringList() << "panne" << "maintenance" << "hors"
                                                             << "reparation" << "indisponible" << "accident";
        QSqlQuery q;
        q.prepare(QString("SELECT IMMATRICULATION, TYPE, MODELE, ETAT FROM %1 ORDER BY IMMATRICULATION").arg(Vehicule::table()));
        if (executer(q)) {
            while (q.next()) {
                RessourceDispo d;
                d.genre = QObject::tr("Véhicule");
                const QString immat = q.value(0).toString();
                const QString etat = q.value(3).toString();
                d.designation = immat + " – " + q.value(1).toString();
                d.detail = (q.value(2).toString().isEmpty() ? QString() : q.value(2).toString() + " · ")
                           + QObject::tr("état : ") + (etat.isEmpty() ? "—" : etat);
                if (contientUn(etat, horsService)) {
                    d.libre = false;
                    d.statut = QObject::tr("Indisponible – %1").arg(etat);
                } else if (vehOcc.contains(immat)) {
                    d.libre = false;
                    d.statut = occupe(vehOcc.value(immat));
                } else {
                    d.libre = true;
                    d.statut = QObject::tr("Libre");
                }
                r.push_back(d);
            }
        }
    }
    trier(debut);

    // ---- équipements
    debut = r.size();
    {
        static const QStringList mauvaisEtat = QStringList() << "hors" << "defect" << "mauvais" << "perim"
                                                             << "casse" << "reparation";
        QSqlQuery q;
        q.prepare("SELECT ID_EQUIPEMENT, CATEGORIE, QUANTITE, ETAT, TO_CHAR(DATE_PEREMPTION, 'YYYY-MM-DD'), IMMATRICULATION "
                  "FROM EQUIPEMENTS ORDER BY CATEGORIE, ID_EQUIPEMENT");
        if (executer(q)) {
            while (q.next()) {
                RessourceDispo d;
                d.genre = QObject::tr("Équipement");
                const QString cle = q.value(0).toString();
                const int quantite = q.value(2).toInt();
                const QString etat = q.value(3).toString();
                const QDate peremption = QDate::fromString(q.value(4).toString(), "yyyy-MM-dd");
                const QString immat = q.value(5).toString();
                const int utilise = eqOcc.value(cle).size();
                d.designation = q.value(1).toString();
                d.detail = QObject::tr("quantité : %1").arg(quantite) + " · "
                           + (immat.isEmpty() ? QObject::tr("dépôt") : QObject::tr("dans le véhicule %1").arg(immat));
                if (contientUn(etat, mauvaisEtat)) {
                    d.statut = QObject::tr("Indisponible – état : %1").arg(etat);
                } else if (peremption.isValid() && peremption <= QDate::currentDate()) {
                    d.statut = QObject::tr("Périmé depuis le %1").arg(peremption.toString("dd/MM/yyyy"));
                } else if (quantite - utilise <= 0) {
                    d.statut = eqOcc.contains(cle) ? QObject::tr("Épuisé – utilisé par l'intervention n° %1").arg(eqOcc.value(cle).join(", "))
                                                   : QObject::tr("Stock vide");
                } else {
                    d.libre = true;
                    d.statut = QObject::tr("Libre – %1 disponible(s)").arg(quantite - utilise);
                }
                r.push_back(d);
            }
        }
    }
    trier(debut);
    return r;
}

bool Affectation::enregistrer(int idIntervention, const PropositionAffectation &p)
{
    if (idIntervention <= 0 || p.vehicules.isEmpty() || p.employes.isEmpty()) {
        g_erreur = QObject::tr("Affectation incomplète : il faut au moins un véhicule et un employé.");
        return false;
    }
    assurerTablesLiaison();                           // évite ORA-00942 si les tables de liaison manquent
    QSqlDatabase db = QSqlDatabase::database();
    const bool transaction = db.transaction();        // tout ou rien (si le pilote le permet)
    auto echec = [&]() { if (transaction) db.rollback(); return false; };

    QSqlQuery q;
    for (int i = 0; i < p.rappels.size(); ++i) {       // employés rappelés : retirés de leur intervention d'origine
        q.prepare("DELETE FROM PARTICIPER_UTILISER WHERE ID_EMPLOYE = :e AND ID_INTERVENTION = :s");
        q.bindValue(":e", p.rappels[i].idEmploye);
        q.bindValue(":s", p.rappels[i].idSource);
        if (!executer(q)) return echec();
    }
    q.prepare("DELETE FROM PARTICIPER_UTILISER WHERE ID_INTERVENTION = :id");
    q.bindValue(":id", idIntervention);
    if (!executer(q)) return echec();
    q.prepare("DELETE FROM NECESSITER WHERE ID_INTERVENTION = :id");
    q.bindValue(":id", idIntervention);
    if (!executer(q)) return echec();

    for (int i = 0; i < p.employes.size(); ++i) {
        q.prepare("INSERT INTO PARTICIPER_UTILISER (ID_EMPLOYE, IMMATRICULATION, ID_INTERVENTION) VALUES (:e, :v, :i)");
        q.bindValue(":e", p.employes[i].id);
        q.bindValue(":v", p.employes[i].immat);
        q.bindValue(":i", idIntervention);
        if (!executer(q)) return echec();
    }
    for (int i = 0; i < p.equipements.size(); ++i) {
        q.prepare("INSERT INTO NECESSITER (ID_EQUIPEMENT, ID_INTERVENTION) VALUES (:e, :i)");
        q.bindValue(":e", p.equipements[i].id);
        q.bindValue(":i", idIntervention);
        if (!executer(q)) return echec();
    }
    if (transaction && !db.commit()) {
        g_erreur = db.lastError().text();
        db.rollback();
        return false;
    }
    return true;
}


// ---------------------------------------------------------------- ce qui manque / renforts externes
QString Affectation::manque(const Intervention &it, bool *complet)
{
    const PropositionAffectation p = proposer(it);
    QStringList l;
    if (p.manqueEmployes > 0)
        l << QObject::tr("%1 employé(s)").arg(p.manqueEmployes);
    if (p.manqueVehicules > 0)
        l << QObject::tr("%1 véhicule(s)").arg(p.manqueVehicules);
    if (complet)
        *complet = l.isEmpty() && !p.employes.isEmpty() && !p.vehicules.isEmpty();
    return l.join(", ");
}

// Table RENFORT de la base commune : créée si elle manque, colonnes ajoutées si besoin
// (aucune donnée existante n'est modifiée). Remplace l'ancien script sql/renforts.sql.
bool Affectation::assurerTableRenfort()
{
    static QString pourConnexion;
    const QSqlDatabase db = QSqlDatabase::database();
    const QString cleCnx = db.databaseName() + QLatin1Char('|') + db.userName();
    if (pourConnexion == cleCnx)
        return true;

    QSqlQuery q;
    q.prepare("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME = 'RENFORT'");
    if (!q.exec() || !q.next())
        return false;
    if (q.value(0).toInt() == 0) {
        QSqlQuery c;
        if (!c.exec("CREATE TABLE RENFORT ("
                    " ID_RENFORT NUMBER PRIMARY KEY,"
                    " ID_INTERVENTION NUMBER NOT NULL,"
                    " ORGANISME VARCHAR2(100),"
                    " DETAIL VARCHAR2(300),"
                    " NB_VEHICULES NUMBER(3) DEFAULT 0,"
                    " TYPE_VEHICULE VARCHAR2(60),"
                    " NB_EMPLOYES NUMBER(3) DEFAULT 0,"
                    " PROFIL_EMPLOYE VARCHAR2(60),"
                    " DATE_DEMANDE DATE DEFAULT SYSDATE)")) {
            g_erreur = c.lastError().text();
            qWarning() << "RENFORT non créée :" << g_erreur;
            return false;
        }
    } else {
        // table déjà là (ancien script) : on ajoute seulement les colonnes qui manquent
        const QStringList colonnes = { "NB_VEHICULES NUMBER(3) DEFAULT 0", "TYPE_VEHICULE VARCHAR2(60)",
                                       "NB_EMPLOYES NUMBER(3) DEFAULT 0", "PROFIL_EMPLOYE VARCHAR2(60)",
                                       "DATE_DEMANDE DATE DEFAULT SYSDATE", "DETAIL VARCHAR2(300)" };
        for (const QString &def : colonnes) {
            const QString nom = def.section(' ', 0, 0);
            QSqlQuery e;
            e.prepare("SELECT COUNT(*) FROM USER_TAB_COLUMNS WHERE TABLE_NAME = 'RENFORT' AND COLUMN_NAME = :c");
            e.bindValue(":c", nom);
            if (e.exec() && e.next() && e.value(0).toInt() == 0) {
                QSqlQuery a;
                if (!a.exec("ALTER TABLE RENFORT ADD (" + def + ")"))
                    qWarning() << "RENFORT : colonne" << nom << "non ajoutée :" << a.lastError().text();
            }
        }
    }
    pourConnexion = cleCnx;
    return true;
}

QMap<int, QString> Affectation::renforts()
{
    QMap<int, QString> m;
    assurerTableRenfort();
    QSqlQuery q;
    q.prepare("SELECT ID_INTERVENTION, ORGANISME, NVL(NB_VEHICULES, 0), TYPE_VEHICULE, "
              "NVL(NB_EMPLOYES, 0), PROFIL_EMPLOYE FROM RENFORT");
    if (q.exec()) {
        while (q.next()) {
            QString t = q.value(1).toString();
            QStringList quoi;
            if (q.value(2).toInt() > 0)
                quoi << QString("%1 %2").arg(q.value(2).toInt()).arg(q.value(3).toString().toLower());
            if (q.value(4).toInt() > 0)
                quoi << QString("%1 %2").arg(q.value(4).toInt()).arg(q.value(5).toString().toLower());
            if (!quoi.isEmpty())
                t += " (" + quoi.join(", ") + ")";
            m.insert(q.value(0).toInt(), t);
        }
    } else {                                           // très ancienne table : organisme seul
        QSqlQuery q2;
        if (q2.exec("SELECT ID_INTERVENTION, ORGANISME FROM RENFORT"))
            while (q2.next())
                m.insert(q2.value(0).toInt(), q2.value(1).toString());
    }
    return m;
}

bool Affectation::demanderRenfort(int idIntervention, const QString &organisme, const QString &detail)
{
    return demanderRenfort(idIntervention, organisme, 0, QString(), 0, QString(), detail);
}

bool Affectation::demanderRenfort(int idIntervention, const QString &organisme,
                                  int nbVehicules, const QString &typeVehicule,
                                  int nbEmployes, const QString &profilEmploye, const QString &detail)
{
    if (!assurerTableRenfort())
        return false;
    annulerRenfort(idIntervention);                   // une seule demande à la fois par intervention
    QSqlQuery qid;
    int id = 1;
    if (qid.exec("SELECT NVL(MAX(ID_RENFORT), 0) + 1 FROM RENFORT") && qid.next())
        id = qid.value(0).toInt();
    QSqlQuery q;
    q.prepare("INSERT INTO RENFORT (ID_RENFORT, ID_INTERVENTION, ORGANISME, DETAIL, NB_VEHICULES, TYPE_VEHICULE, "
              "NB_EMPLOYES, PROFIL_EMPLOYE, DATE_DEMANDE) VALUES (?, ?, ?, ?, ?, ?, ?, ?, SYSDATE)");
    q.addBindValue(id);
    q.addBindValue(idIntervention);
    q.addBindValue(organisme.left(100));
    q.addBindValue(detail.left(300));
    q.addBindValue(nbVehicules);
    q.addBindValue(typeVehicule.left(60));
    q.addBindValue(nbEmployes);
    q.addBindValue(profilEmploye.left(60));
    return executer(q);
}

bool Affectation::annulerRenfort(int idIntervention)
{
    QSqlQuery q;
    q.prepare("DELETE FROM RENFORT WHERE ID_INTERVENTION = :i");
    q.bindValue(":i", idIntervention);
    return executer(q);
}