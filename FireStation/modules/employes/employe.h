#ifndef EMPLOYE_H
#define EMPLOYE_H

// ===========================================================================
//  employe.h : SEUL fichier d'en-tete du module Employe.
//  Il regroupe :
//    1. Employe            : entite EMPLOYE (modele, CRUD, connexion, roles, calendrier)
//    2. FaceTemplate       : empreinte (gabarit) du visage + comparaison
//    3. FaceCaptureDialog  : fenetre camera (enregistrement du Face ID et connexion)
//    4. LoginDialog        : fenetre de connexion (nom d'utilisateur + mot de passe, ou Face ID)
//    5. Session            : utilisateur connecte + droits d'acces par role
//  (anciens fichiers facetemplate.h, facecapture.h, logindialog.h, session.h)
// ===========================================================================

#include <QByteArray>
#include <QDate>
#include <QDialog>
#include <QImage>
#include <QMap>
#include <QPair>
#include <QRect>
#include <QSqlQueryModel>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>
#include <cmath>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QAbstractVideoSurface>
#include <QVideoFrame>
#endif

class QAction;
class QCamera;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTimer;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
class QMediaCaptureSession;
class QVideoSink;
#endif

// ===========================================================================
//  1. EMPLOYE
// ===========================================================================
// Entite EMPLOYE : attributs du MLD (id, nom, prenom, photo, grade, specialite, telephone)
// + statut de presence, emploi du temps (garde) et indicateur volontaire.
// Le calendrier de travail est stocke dans la table EMPLOYE (colonnes PLANNING_JOUR, JOUR, GARDE).
class Employe
{
public:
    Employe() = default;
    Employe(int id, const QString &nom, const QString &prenom, const QString &photo,
            int grade, const QString &specialite, const QString &telephone,
            const QString &statut = "En service", const QString &garde = "Aucune",
            bool volontaire = false);

    // getters
    int     getId() const         { return id; }
    QString getNom() const        { return nom; }
    QString getPrenom() const     { return prenom; }
    QString getPhoto() const      { return photo; }
    int     getGrade() const      { return grade; }
    QString getSpecialite() const { return specialite; }
    QString getTelephone() const  { return telephone; }
    QString getStatut() const     { return statut; }
    QString getGarde() const      { return garde; }
    bool    isVolontaire() const  { return volontaire; }
    QString nomComplet() const    { return (nom + " " + prenom).trimmed(); }
    QString getRole() const       { return role; }          // CHEF / RH / EMPLOYE
    QString getUsername() const   { return username; }      // prenom.nom
    bool    hasFaceId() const     { return faceEnregistre; }

    // setters
    void setId(int v)                     { id = v; }
    void setNom(const QString &v)         { nom = v; }
    void setPrenom(const QString &v)      { prenom = v; }
    void setPhoto(const QString &v)       { photo = v; }
    void setGrade(int v)                  { grade = v; }
    void setSpecialite(const QString &v)  { specialite = v; }
    void setTelephone(const QString &v)   { telephone = v; }
    void setStatut(const QString &v)      { statut = v; }
    void setGarde(const QString &v)       { garde = v; }
    void setVolontaire(bool v)            { volontaire = v; }
    void setRole(const QString &v)        { role = v; }
    void setFaceTemplate(const QString &v){ faceTemplate = v; }   // gabarit du visage (Face ID)
    void setCodeAcces(const QString &v)   { codeAcces = v; }      // code Face ID = mot de passe

    // ----- CRUD -----
    bool            ajouter();
    QSqlQueryModel *afficher();
    bool            supprimer(int id);
    bool            modifier();

    // ----- outils -----
    static bool            changerStatut(int id, const QString &statut);
    static bool            changerGarde(int id, const QString &garde);
    static bool            changerGardes(const QVector<QPair<int, QString>> &liste);
    static QVector<Employe> chargerTous();
    static QString         derniereErreur();

    // ----- connexion / roles / Face ID -----
    static QString roleLabel(const QString &code);                 // "CHEF" -> "Chef de centre"
    static QString usernameBase(const QString &nom, const QString &prenom);   // "prenom.nom" sans accents
    static bool    preparerBase();            // ajoute les colonnes manquantes (role, username, mot de passe, face)
    static bool    creerChefParDefaut();      // cree rayen.chef / admin123 si aucun chef n'a de compte
    static bool    authentifier(const QString &username, const QString &motDePasse, Employe &out);
    static bool    identifierParVisage(const QString &faceTemplate, const QString &usernameFiltre,
                                       Employe &out, double &score);

    // ----- calendrier de travail (colonnes de la table EMPLOYE) -----
    static bool                 assurerTablePlanning();   // conservee pour compatibilite (ne fait rien)
    static QMap<QDate, QString> chargerPlanning(int idEmploye);
    static bool                 affecterJour(int idEmploye, const QDate &jour, const QString &garde);
    static bool                 retirerJour(int idEmploye, const QDate &jour);

private:
    int     id = 0;
    QString nom, prenom, photo;
    int     grade = 1;
    QString specialite = "Fire";
    QString telephone;
    QString statut = "En service";
    QString garde = "Aucune";
    bool    volontaire = false;
    QString role = "EMPLOYE";
    QString username;
    bool    faceEnregistre = false;
    QString faceTemplate;     // transitoire : ecrit en base par ajouter() / modifier()
    QString codeAcces;        // transitoire : mot de passe en clair, jamais stocke (seul le hash l'est)
};

// ===========================================================================
//  2. FACE TEMPLATE : empreinte du visage (ancien facetemplate.h)
// ===========================================================================
// Principe : on decoupe la zone de l'ovale de guidage, on la reduit a 16x20 pixels gris,
// on retire la luminosite moyenne et on normalise. Deux gabarits se comparent par correlation.
// Le format stocke dans Oracle (FACE_TEMPLATE) est INCHANGE : les visages deja enregistres
// restent valables.
// Amelioration de la comparaison (connexion) :
//   - seul l'interieur de l'ovale du visage est compare (le fond / les cheveux ne comptent plus) ;
//   - la capture de connexion fournit plusieurs variantes (visage un peu plus pres / plus loin,
//     un peu decale) : on garde la meilleure. Le visage n'a plus besoin d'etre exactement
//     a la meme place que lors de l'enregistrement.
// Methode legere (Qt seulement) : suffisante pour le projet, pas un systeme biometrique de securite.
namespace FaceTemplate {

constexpr double kOvalRx = 0.19;      // demi-largeur de l'ovale (fraction de la largeur de l'image)
constexpr double kOvalRy = 0.38;      // demi-hauteur de l'ovale (fraction de la hauteur)
constexpr int    kW = 16;
constexpr int    kH = 20;
constexpr double kThreshold = 0.4;   // similarite minimale pour accepter un visage (a ajuster si besoin)
constexpr double kMarge = 0.02;       // ecart minimal entre les 2 meilleurs visages (sans nom d'utilisateur)

// Presence d'un visage dans l'ovale : couleur de peau + relief des traits
inline bool looksLikeFace(const QImage &img)
{
    const QImage s = img.scaled(160, 120, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                         .convertToFormat(QImage::Format_RGB32);
    const double cx = 80.0, cy = 60.0, rx = kOvalRx * 160.0, ry = kOvalRy * 120.0;
    int inside = 0, skin = 0;
    double sum = 0.0, sum2 = 0.0;
    for (int y = 0; y < s.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(s.constScanLine(y));
        for (int x = 0; x < s.width(); ++x) {
            const double dx = (x - cx) / rx, dy = (y - cy) / ry;
            if (dx * dx + dy * dy > 1.0) continue;
            const double r = qRed(line[x]), g = qGreen(line[x]), b = qBlue(line[x]);
            const double Y  = 0.299 * r + 0.587 * g + 0.114 * b;
            const double Cb = 128.0 - 0.168736 * r - 0.331264 * g + 0.5 * b;
            const double Cr = 128.0 + 0.5 * r - 0.418688 * g - 0.081312 * b;
            ++inside;
            sum += Y;
            sum2 += Y * Y;
            if (Cb >= 77 && Cb <= 127 && Cr >= 133 && Cr <= 173 && Y > 50) ++skin;
        }
    }
    if (inside == 0) return false;
    const double ratio = double(skin) / inside;
    const double mean = sum / inside;
    const double sd = std::sqrt(qMax(0.0, sum2 / inside - mean * mean));
    return ratio >= 0.45 && sd >= 14.0 && mean > 45.0 && mean < 235.0;
}

inline void normaliser(QVector<float> &v)
{
    double mean = 0.0;
    for (float f : v) mean += f;
    mean /= qMax(1, int(v.size()));
    double norm = 0.0;
    for (float &f : v) { f -= float(mean); norm += double(f) * f; }
    norm = std::sqrt(norm);
    if (norm < 1e-6) return;
    for (float &f : v) f = float(f / norm);
}

// Vecteur de caracteristiques d'une zone ovale (centre decale de dx, dy ; taille multipliee par scale)
inline QVector<float> featuresAt(const QImage &img, double scale, double dx, double dy)
{
    const QImage s = img.convertToFormat(QImage::Format_RGB32);
    const int w = s.width(), h = s.height();
    const double rx = kOvalRx * scale, ry = kOvalRy * scale;
    const double cx = 0.5 + dx, cy = 0.5 + dy;
    QRect r(int(w * (cx - rx)), int(h * (cy - ry)), int(w * 2 * rx), int(h * 2 * ry));
    r = r.intersected(s.rect());
    if (r.width() < 4 || r.height() < 4) return {};
    const QImage g = s.copy(r)
                         .scaled(kW * 4, kH * 4, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                         .scaled(kW, kH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                         .convertToFormat(QImage::Format_Grayscale8);
    QVector<float> v;
    v.reserve(kW * kH);
    for (int y = 0; y < g.height(); ++y) {
        const uchar *line = g.constScanLine(y);
        for (int x = 0; x < g.width(); ++x)
            v.append(float(line[x]));
    }
    normaliser(v);
    return v;
}

// Vecteur de caracteristiques d'une image de camera (deja retournee en miroir) : zone de l'ovale
inline QVector<float> features(const QImage &img)
{
    return featuresAt(img, 1.0, 0.0, 0.0);
}

// Variantes pour la connexion : 3 tailles x 9 positions autour de l'ovale
inline QVector<QVector<float>> variants(const QImage &img)
{
    QVector<QVector<float>> out;
    const double scales[] = {1.0, 0.9, 1.1};
    const double offs[] = {0.0, -0.03, 0.03};
    for (double sc : scales)
        for (double oy : offs)
            for (double ox : offs) {
                QVector<float> v = featuresAt(img, sc, ox, oy);
                if (v.size() == kW * kH) out.append(v);
            }
    return out;
}

// Moyenne de plusieurs captures (reduit le bruit d'une seule image)
inline QVector<float> average(const QVector<QVector<float>> &list)
{
    if (list.isEmpty()) return {};
    QVector<float> m(list.first().size(), 0.0f);
    for (const QVector<float> &v : list)
        if (v.size() == m.size())
            for (int i = 0; i < m.size(); ++i) m[i] += v[i];
    normaliser(m);
    return m;
}

// Texte stocke dans Oracle (VARCHAR2) : un octet signe par valeur, en base64
inline QString encode(const QVector<float> &v)
{
    QByteArray b;
    b.reserve(v.size());
    for (float f : v)
        b.append(char(qBound(-127, qRound(f * 400.0f), 127)));
    return QString::fromLatin1(b.toBase64());
}

inline QVector<float> decode(const QString &text)
{
    const QByteArray b = QByteArray::fromBase64(text.trimmed().toLatin1());
    if (b.size() != kW * kH) return {};
    QVector<float> v;
    v.reserve(b.size());
    for (char c : b) v.append(float(qint8(c)));
    normaliser(v);
    return v;
}

// Plusieurs gabarits dans un seul texte, separes par ';' (utilise seulement en memoire, a la connexion)
inline QString encodeList(const QVector<QVector<float>> &list)
{
    QStringList parts;
    for (const QVector<float> &v : list)
        if (!v.isEmpty()) parts << encode(v);
    return parts.join(';');
}

inline QVector<QVector<float>> decodeList(const QString &text)
{
    QVector<QVector<float>> out;
    const QStringList parts = text.split(';', Qt::SkipEmptyParts);
    for (const QString &p : parts) {
        QVector<float> v = decode(p);
        if (!v.isEmpty()) out.append(v);
    }
    return out;
}

// Masque ovale sur la grille 16x20 : on ne compare que le visage (pas le fond ni les coins)
inline const QVector<float> &masque()
{
    static const QVector<float> m = [] {
        QVector<float> v(kW * kH, 0.0f);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const double dx = (x + 0.5 - kW / 2.0) / (kW / 2.0);
                const double dy = (y + 0.5 - kH / 2.0) / (kH / 2.0);
                v[y * kW + x] = (dx * dx + dy * dy <= 0.9) ? 1.0f : 0.0f;
            }
        return v;
    }();
    return m;
}

// Correlation entre deux gabarits (interieur de l'ovale) : 1 = identiques
inline double similarity(const QVector<float> &a, const QVector<float> &b)
{
    if (a.isEmpty() || a.size() != b.size() || a.size() != kW * kH) return -1.0;
    const QVector<float> &m = masque();
    double ma = 0.0, mb = 0.0, n = 0.0;
    for (int i = 0; i < a.size(); ++i)
        if (m[i] > 0.0f) { ma += a[i]; mb += b[i]; n += 1.0; }
    if (n < 1.0) return -1.0;
    ma /= n;
    mb /= n;
    double dot = 0.0, na = 0.0, nb = 0.0;
    for (int i = 0; i < a.size(); ++i) {
        if (m[i] <= 0.0f) continue;
        const double x = a[i] - ma, y = b[i] - mb;
        dot += x * y;
        na += x * x;
        nb += y * y;
    }
    if (na < 1e-9 || nb < 1e-9) return -1.0;
    return dot / std::sqrt(na * nb);
}

// Meilleure similarite entre un visage enregistre et les variantes de la capture
inline double bestSimilarity(const QVector<float> &stored, const QVector<QVector<float>> &live)
{
    double best = -1.0;
    for (const QVector<float> &v : live)
        best = qMax(best, similarity(stored, v));
    return best;
}

} // namespace FaceTemplate

// ===========================================================================
//  3. FENETRE CAMERA (ancien facecapture.h)
// ===========================================================================
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
// Qt5 : recupere les images de la camera (surface video personnalisee)
class FrameGrabber : public QAbstractVideoSurface
{
    Q_OBJECT
public:
    explicit FrameGrabber(QObject *parent = nullptr) : QAbstractVideoSurface(parent) {}
    QList<QVideoFrame::PixelFormat> supportedPixelFormats(
        QAbstractVideoBuffer::HandleType type = QAbstractVideoBuffer::NoHandle) const override;
    bool present(const QVideoFrame &frame) override;
signals:
    void frameReady(const QImage &img);
};
#endif

// Fenetre camera : scanne le visage pendant 3 s et fournit son gabarit (faceTemplate()).
// Utilisee pour l'enregistrement du Face ID d'un employe et pour la connexion.
class FaceCaptureDialog : public QDialog
{
    Q_OBJECT
public:
    FaceCaptureDialog(const QString &titre, const QString &consigne, QWidget *parent = nullptr);
    ~FaceCaptureDialog() override;
    QString faceTemplate() const   { return m_template; }        // gabarit a enregistrer (1 visage)
    QString loginTemplates() const { return m_loginTemplates; }  // variantes pour la connexion

protected:
    void closeEvent(QCloseEvent *e) override;

private slots:
    void onFrame(const QImage &raw);
    void startScan();
    void tickScan();

private:
    void startCamera();
    void stopCamera();
    void setStatus(const QString &text, const QString &color = "#37474f");

    QLabel *m_view = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_btnScan = nullptr;
    QProgressBar *m_bar = nullptr;
    QTimer *m_scanTimer = nullptr;

    QCamera *m_camera = nullptr;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QMediaCaptureSession *m_session = nullptr;
    QVideoSink *m_sink = nullptr;
#else
    FrameGrabber *m_grabber = nullptr;
#endif

    bool m_cameraOk = false;
    bool m_scanning = false;
    bool m_lastOk = false;
    int  m_elapsedMs = 0;
    int  m_framesTotal = 0;
    int  m_framesOk = 0;
    QVector<QVector<float>> m_samples;   // gabarits des images ou un visage est detecte
    QString m_template;

    // image moyenne (gris) des images ou un visage est detecte : sert aux variantes de connexion
    QVector<float> m_acc;
    int m_accW = 0, m_accH = 0, m_accN = 0;
    QString m_loginTemplates;
};

// ===========================================================================
//  4. FENETRE DE CONNEXION (ancien logindialog.h)
// ===========================================================================
// Fenetre de connexion affichee au demarrage (avant la fenetre principale).
// Deux moyens : nom d'utilisateur (prenom.nom) + mot de passe (code Face ID), ou reconnaissance faciale.
// L'image du panneau gauche est images/sidebar.png (+ images/logo.png) du fichier resources.qrc.
class LoginDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LoginDialog(QWidget *parent = nullptr);
    Employe user() const { return m_user; }

private slots:
    void onLogin();
    void onFaceLogin();
    void toggleEye();

private:
    void showError(const QString &msg);
    void registerFailure();

    QLineEdit *m_user_edit = nullptr;
    QLineEdit *m_pass_edit = nullptr;
    QAction *m_eye = nullptr;
    QLabel *m_error = nullptr;
    QPushButton *m_btnLogin = nullptr;
    QPushButton *m_btnFace = nullptr;
    QTimer *m_lockTimer = nullptr;
    int m_fails = 0;
    Employe m_user;
};

// ===========================================================================
//  5. SESSION (ancien session.h) : utilisateur connecte + droits d'acces par role
//   CHEF    (Chef de centre)   : tous les modules
//   RH      (Responsable RH)   : employes (Equipe), vehicules, equipements
//   EMPLOYE (Employe)          : interventions, zones de couverture, sensibilisation, equipements
// ===========================================================================
namespace Session {

enum class Module {
    Dashboard, Interventions, Equipe, Vehicules, Equipements, Zones,
    Carte, Sensibilisation, Volontaires, Parametres
};

inline Employe &user()
{
    static Employe u;
    return u;
}

inline void set(const Employe &e) { user() = e; }

inline bool can(Module m)
{
    const QString r = user().getRole();
    if (r == "CHEF")
        return true;
    if (r == "RH")
        return m == Module::Equipe || m == Module::Vehicules || m == Module::Equipements;
    if (r == "EMPLOYE")
        return m == Module::Interventions || m == Module::Zones || m == Module::Sensibilisation
            || m == Module::Equipements;
    return false;
}

inline bool isChef() { return user().getRole() == "CHEF"; }

} // namespace Session

#endif // EMPLOYE_H
