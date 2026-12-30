#ifndef LECTEURRFID_H
#define LECTEURRFID_H

// =====================================================================================
//  3e travail Arduino : identification et vérification des pompiers (badge RFID)
//
//  « Lorsqu'une intervention est déclenchée, la caserne doit vérifier quels employés sont
//    présents et disponibles avant de les affecter. »
//
//  IN  : le pompier présente son badge devant le lecteur RC522 (+ bip du buzzer)
//        -> l'Arduino lit l'identifiant (UID) et l'envoie à Qt :  UID:A033CC55
//  BD  : Qt cherche l'employé du badge (BADGE_RFID -> EMPLOYE), vérifie qu'il est
//        « En service » et pas déjà engagé sur une intervention non terminée
//        (PARTICIPER_UTILISER), enregistre sa présence (PRESENCE_RFID)
//  OUT : Qt répond  LCD:<ligne 1>|<ligne 2>|V   (V = disponible, LED verte, 1 bip)
//                   LCD:<ligne 1>|<ligne 2>|R   (R = refusé,   LED rouge, 3 bips)
//        -> l'écran LCD 16x2 affiche l'état.
//
//  Associer un badge : page « Badges RFID » du module Employés -> choisir l'employé ->
//  « Associer le prochain badge » -> le badge présenté ensuite lui est attribué.
//
//  Protocole (9600 bauds, une ligne = un message) :
//    Arduino -> Qt : RFID_PRET (démarrage), UID:<hexadécimal>
//    Qt -> Arduino : LCD:<ligne1>|<ligne2>|<V ou R>
// =====================================================================================

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QSerialPort>
#include <QString>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTableWidget;
class QTimer;

struct ResultatBadge {
    QString   uid;
    int       idEmploye = -1;       // -1 : badge inconnu
    QString   nom;                  // « Nom Prénom »
    int       grade = 0;
    QString   specialite;
    QString   statut;               // « En service », « En pause »…
    bool      disponible = false;
    QString   detail;               // « Disponible », « Occupé – intervention n° 12 », « En pause »…
    QDateTime quand;
};

struct BadgeAssocie {
    QString uid;
    int     idEmploye = 0;
    QString nom;
    QString depuis;
};

struct PresenceJour {
    int     idEmploye = 0;
    QString nom;
    int     grade = 0;
    QString premier, dernier;       // heures du 1er et du dernier passage
    int     passages = 0;
    bool    disponible = false;
    QString detail;
};

class LecteurRfid : public QObject
{
    Q_OBJECT
public:
    explicit LecteurRfid(QObject *parent = nullptr);
    ~LecteurRfid() override;
    static LecteurRfid *instance();

    bool    estConnecte() const;
    QString etat() const { return m_etat; }

    // Associer le PROCHAIN badge présenté à un employé (page « Badges RFID »)
    void armerAssociation(int idEmploye, const QString &nom);
    void annulerAssociation();
    bool associationEnCours() const { return m_idAssociation > 0; }

    // Base de données (tables créées si elles manquent, rien d'autre n'est modifié)
    static bool creerTables();
    static ResultatBadge verifier(const QString &uid);                 // lecture seule
    static bool associer(const QString &uid, int idEmploye, QString *erreur = nullptr);
    static bool retirerBadges(int idEmploye);
    static QVector<BadgeAssocie> badges();
    static QVector<PresenceJour> presencesDuJour();
    static QString texteLcd(const QString &s);                         // 16 caractères, sans accents

signals:
    void etatChange(const QString &texte);
    void badgeLu(const ResultatBadge &r);          // un badge vient d'être vérifié
    void badgesModifies();                         // association / retrait
    void journal(const QString &texte);

private slots:
    void essayerConnexion();
    void lire();
    void erreurPort(QSerialPort::SerialPortError e);

private:
    void traiterLigne(const QString &ligne);
    void traiterUid(const QString &uid);
    void repondre(const QString &l1, const QString &l2, bool vert);
    void fermerPort();
    void definirEtat(const QString &t);
    static void enregistrerPassage(const ResultatBadge &r);

    QSerialPort *m_port = nullptr;
    QTimer *m_reconnexion = nullptr;
    QTimer *m_verification = nullptr;
    bool m_verifie = false;
    QByteArray m_tampon;
    QString m_etat;
    int m_idAssociation = -1;
    QString m_nomAssociation;
    static LecteurRfid *s_instance;
};

// Page du module Employés : état du lecteur, dernier badge, association, présents du jour
class PageBadgesRfid : public QWidget
{
    Q_OBJECT
public:
    explicit PageBadgesRfid(int idEmployeSelectionne, QWidget *parent = nullptr);

signals:
    void retour();

private:
    void remplirEmployes(int idSelection);
    void rafraichirBadges();
    void rafraichirPresences();
    void afficherResultat(const ResultatBadge &r);
    void ajouterJournal(const QString &t);

    QLabel *m_lblEtat = nullptr;
    QLabel *m_lblNom = nullptr;
    QLabel *m_lblDetail = nullptr;
    QLabel *m_lblUid = nullptr;
    QComboBox *m_comboEmploye = nullptr;
    QPushButton *m_btnAssocier = nullptr;
    QLabel *m_lblAssociation = nullptr;
    QTableWidget *m_tableBadges = nullptr;
    QTableWidget *m_tablePresences = nullptr;
    QListWidget *m_journal = nullptr;
};

#endif // LECTEURRFID_H
