#ifndef GESTIONINTERVENTIONS_H
#define GESTIONINTERVENTIONS_H

#include <QDateTime>
#include <QMap>
#include <QSet>
#include <QVector>
#include <QWidget>

#include "affectation.h"
#include "intervention.h"

class ArduinoBarriere;
class QCheckBox;
class QComboBox;
class QListWidget;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTimeEdit;
class QTimer;
class ItineraireWidget;

QT_BEGIN_NAMESPACE
namespace Ui { class GestionInterventions; }
QT_END_NAMESPACE

// Une seule page, sans formulaire ni fenêtre :
//  - « Ajouter » insère une ligne vide EN HAUT du tableau, « Modifier » (ou double-clic) transforme
//    la ligne choisie en ligne éditable : on saisit directement dans les cellules ;
//  - un bandeau placé juste au-dessus du tableau porte les boutons Enregistrer / Annuler
//    (Entrée / Échap au clavier), la confirmation de suppression, la fiche « Consulter »
//    et les messages ;
//  - les statistiques remplacent le tableau, avec un bouton « Retour à la liste ».
// Seul l'export PDF ouvre une boîte de dialogue (choix du fichier).
// Ce qui manque à une intervention EN ATTENTE (calculé par Affectation::manque, mis en cache quelques secondes)
struct ManqueInfo { QString texte; bool complet = false; QDateTime quand; };

class GestionInterventions : public QWidget
{
    Q_OBJECT

public:
    explicit GestionInterventions(QWidget *parent = nullptr);
    ~GestionInterventions();

private slots:
    void rafraichir();              // recharge le tableau depuis Oracle (filtres + recherche + tri)
    void ajouter();                 // ligne vide en haut du tableau
    void modifier();                // ligne sélectionnée -> éditable
    void supprimer();               // demande la confirmation dans le bandeau
    void consulter();               // fiche de lecture dans le bandeau
    void bandeauValider();          // bouton principal du bandeau (selon le contexte)
    void bandeauAnnuler();          // bouton secondaire du bandeau (selon le contexte)
    void enregistrerEdition();
    void annulerEdition();
    void confirmerSuppression();
    void majBoutons();              // active / désactive les boutons selon la sélection et le mode
    void exporterPdf();
    void trierParDate();
    void trierParId();
    void afficherStats();           // bascule tableau <-> statistiques
    void afficherParcours();        // bascule tableau <-> plan de départ
    void afficherAffectation();     // propose l'affectation de l'intervention sélectionnée
    bool calculerAffectation();     // (re)calcule et affiche la proposition ; false = refusée, page inchangée
    void choisirEmployes();         // fenêtre de choix manuel des employés
    void demanderRenfort();         // renfort externe (protection civile, caserne voisine...) quand rien n'est possible
    void alerteLiberation();        // des ressources se sont libérées : quelle intervention en attente peut être servie
    void validerAffectation();      // enregistre la proposition affichée
    void afficherRessources();      // bascule tableau <-> ressources disponibles
    void fonctionnaliteAVenir();
    // ---- Scénario Arduino AA4 : barrière de la caserne
    void afficherBarriere();        // bascule tableau <-> page « Barrière (Arduino) »
    void barriereConnexion(bool connecte, const QString &port);
    void barriereSaisie(const QString &saisie);   // chiffres tapés au clavier 4x4, en direct
    void barriereDemande(int idIntervention);     // # appuyé : vérification Oracle + réponse
    void barriereJournal(const QString &texte);

private:
    enum Tri { TriId, TriDate };
    enum Mode { ModeListe, ModeAjout, ModeModif };                       // édition dans le tableau
    enum Contexte { CtxAucun, CtxEdition, CtxSuppression, CtxDetail };   // contenu du bandeau
    enum Etat { EtatInfo, EtatOk, EtatErreur, EtatEdition, EtatDanger };
    enum Champ { ChType = 1, ChAdresse = 2, ChDate = 4, ChZone = 8 };    // champs déjà touchés

    // Widgets de la ligne en cours d'édition (valides seulement hors ModeListe)
    struct LigneEdition {
        QComboBox *type = nullptr;
        QLineEdit *adresse = nullptr;
        QDateEdit *date = nullptr;
        QTimeEdit *heure = nullptr;
        QComboBox *zone = nullptr;
        QComboBox *gravite = nullptr;
        QComboBox *statut = nullptr;
    };

    int  idCourant() const;
    void chargerZones();
    void majZoneDepuisAdresse();    // choisit la zone d'après la ville de l'adresse
    QString libelleZone(int idZone) const;
    void montrerListe();
    void mettreAJourCartes();
    void mettreAJourStats(const QVector<Intervention> &toutes);
    void mettreAJourBoutonsTri();
    int  mettreAJourParcours();     // construit le parcours ; renvoie le nombre d'étapes
    void majGraviteCalculee();      // recalcule la gravité (type + zone + heure) dans la ligne en édition
    void creerRessources();         // bouton + page « Ressources disponibles » (créés par le code)
    void remplirRessources();       // recharge la page depuis Oracle
    void creerBarriere();           // bouton + page « Barrière (Arduino) » (index 5 du QStackedWidget)

    // Édition dans le tableau
    void demarrerEdition(Mode mode, const Intervention &modele);
    void terminerEdition();
    QWidget *envelopper(QWidget *a, QWidget *b = nullptr);
    bool verifierEdition(bool strict = false);
    Intervention depuisEdition() const;
    void definirErreur(QWidget *champ, const QString &erreur, bool afficher);

    // Bandeau (messages, boutons Enregistrer / Annuler, confirmation, fiche)
    void bandeau(const QString &texte, Etat etat, const QString &boutonOk = QString(),
                 const QString &boutonAnnuler = QString(), bool permanent = false);
    void message(const QString &texte, Etat etat = EtatInfo);   // message temporaire
    void masquerBandeau();

    Ui::GestionInterventions *ui;
    Tri m_tri;
    bool m_idCroissant;
    bool m_dateCroissante;          // tri par date : false = du plus récent au plus ancien
    QVector<Intervention> m_liste;
    QMap<int, QString> m_risques;   // id zone -> niveau de risque (sert au calcul de la gravité)
    QString m_detailGravite;        // explication du calcul affichée pendant la saisie
    QMap<int, QString> m_zones;     // id -> nom (affichage du tableau et de la fiche)

    PropositionAffectation m_proposition;   // affectation affichée (page Affectation)
    Intervention    m_cibleAffectation;     // intervention en cours d'affectation
    bool            m_manuel = false;       // true : employés choisis à la main
    QVector<int>    m_employesImposes;      // ids des employés choisis à la main
    QPushButton    *m_btnChoisirEmployes = nullptr;
    QPushButton    *m_btnRenfort = nullptr;
    QMap<int, ManqueInfo> m_manques;        // cache « ce qui manque » par intervention en attente
    QSet<int>       m_activesPrecedentes;   // interventions non terminées au dernier rafraîchissement
    bool            m_activesInit = false;
    int  m_idAffectation;                   // intervention concernée

    Mode m_mode;
    Contexte m_contexte;
    int  m_idEdition;               // id de l'intervention en cours de modification (-1 = ajout)
    int  m_ligneEdition;            // ligne du tableau en cours d'édition
    quint32 m_touches;              // champs que l'utilisateur a déjà modifiés (erreurs affichées)
    LigneEdition m_ed;
    QTimer *m_timerMessage;
    // Page « Ressources disponibles » (index 4 du QStackedWidget)
    QPushButton *m_btnRessources = nullptr;
    QWidget *m_pageRessources = nullptr;
    QTableWidget *m_tableRessources = nullptr;
    QLabel *m_lblRessourcesResume = nullptr;
    QCheckBox *m_chkLibres = nullptr;
    ItineraireWidget *m_itineraire = nullptr;     // frise du parcours (créé au premier affichage)
    // Maquette capteur de flamme : état + historique + réglages
    QLabel *m_lblMaquette = nullptr;
    void creerMaquette();
    // Page « Barrière (Arduino) » (index 5 du QStackedWidget) – scénario AA4
    ArduinoBarriere *m_arduino = nullptr;
    QPushButton *m_btnBarriere = nullptr;
    QWidget *m_pageBarriere = nullptr;
    QLabel *m_lblArduinoEtat = nullptr;     // ● Connecté (COM3) / ● Déconnecté
    QLabel *m_lblSaisie = nullptr;          // ce qui est tapé au clavier, en grand
    QLabel *m_lblDecision = nullptr;        // AUTORISÉ / REFUSÉ
    QLabel *m_lblDetail = nullptr;          // raison, statut avant -> après
    QListWidget *m_journal = nullptr;       // historique horodaté
};

#endif // GESTIONINTERVENTIONS_H
