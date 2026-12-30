#ifndef CAPTEURFLAMME_H
#define CAPTEURFLAMME_H

// ===========================================================================
//  Maquette « capteur de flamme » (Arduino branché en USB sur un des PC)
//
//  Arduino -> PC (une ligne par message, 9600 bauds) :
//     READY            la carte a démarré (balayage 0 <-> 180°)
//     FLAMME:<angle>   flamme détectée, servo capteur arrêté à <angle>,
//                      servo pompe tourné vers <angle>, buzzer + LED clignotent
//     POMPE            la pompe est lancée (jusqu'à disparition de la flamme, 20 s max)
//     FIN              flamme éteinte : pompe, buzzer, LED et moteur arrêtés
//     TIMEOUT          16 s sans réponse : alarme coupée, l'intervention RESTE « En attente »
//     RELANCE          4 s après FIN / TIMEOUT : le balayage reprend
//  PC -> Arduino :
//     POMPER           bouton « Pomper / Intervenir » de l'alerte
//
//  À chaque FLAMME, une intervention est créée dans la base COMMUNE (Tailscale) :
//  type Incendie, adresse automatique, date/heure automatiques, gravité « Élevée »,
//  statut « En attente ». Chaque étape est enregistrée dans HISTORIQUE_CAPTEUR.
// ===========================================================================

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QSerialPort>
#include <QString>
#include <QVector>

class QDialog;
class QLabel;
class QPushButton;
class QTimer;
class QWidget;

struct EvenementCapteur {
    int id = 0;
    int idIntervention = 0;
    int angle = -1;
    QString evenement;
    QDateTime quand;
    QString statut;          // statut actuel de l'intervention
    QString adresse;
};

class CapteurFlamme : public QObject
{
    Q_OBJECT
public:
    explicit CapteurFlamme(QWidget *fenetre);
    ~CapteurFlamme() override;

    // Instance créée par la fenêtre principale (nullptr avant la connexion)
    static CapteurFlamme *instance();

    bool    estConnecte() const;
    QString portActuel() const;
    QString etat() const { return m_etat; }

    // Réglages (enregistrés sur ce PC)
    QString portChoisi() const;                 // "" = détection automatique
    void    choisirPort(const QString &nom);
    QString adresse() const;                    // adresse mise dans les interventions créées
    void    setAdresse(const QString &a);

    void pomper();                              // envoie « POMPER » à l'Arduino

    static bool creerTableHistorique();
    static QVector<EvenementCapteur> historique(int max = 300);

    void afficherHistorique(QWidget *parent);
    void afficherReglages(QWidget *parent);

signals:
    void etatChange(const QString &texte);
    void interventionsModifiees();              // le module Interventions se rafraîchit

private slots:
    void lire();
    void essayerConnexion();
    void erreurPort(QSerialPort::SerialPortError e);
    void tic();                                 // compte à rebours de l'alerte

private:
    void traiterLigne(const QString &ligne);
    void surFlamme(int angle);
    void surPompe();
    void surFin();
    void surTimeout();
    int  creerIntervention();
    static void journal(int idIntervention, int angle, const QString &evenement);
    void ouvrirAlerte();
    void fermerAlerte();
    void definirEtat(const QString &t);
    QString chercherPort() const;
    void fermerPort();

    QPointer<QWidget> m_fenetre;
    QSerialPort *m_port = nullptr;
    QTimer *m_reconnexion = nullptr;
    QTimer *m_compte = nullptr;
    QTimer *m_verification = nullptr;   // la carte doit dire « READY » en moins de 6 s
    bool m_verifie = false;
    QByteArray m_tampon;
    QString m_etat;

    // alerte en cours
    int  m_idEnCours = -1;
    int  m_angle = -1;
    int  m_restant = 0;
    bool m_pompeDemandee = false;
    bool m_dejaTerminee = false;   // statut déjà passé à « Terminée » au clic sur Pomper
    bool m_ignoree = false;        // bouton « Ignorer » cliqué
    QPointer<QDialog> m_dialog;
    QLabel *m_lblCompte = nullptr;
    QPushButton *m_btnPomper = nullptr;

    static CapteurFlamme *s_instance;
};

#endif // CAPTEURFLAMME_H
