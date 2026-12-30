#include "zone.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <cmath>
#include <limits>
#include <algorithm>
#include <QStyle>
#include <QTimer>
#include <QFile>
#include <QSaveFile>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlDriver>
#include <QSqlField>
#include <QRegularExpression>
#include <QMessageBox>
#include <QFileDialog>
#include <QSignalBlocker>
#include <QTextStream>
#include <QStandardPaths>
#include <QDir>
#include <QSettings>
#include <QLocale>

// ============================================================
//  ZoneStore
// ============================================================
ZoneStore::ZoneStore(QObject *parent) : QObject(parent)
{
    auto z = [](const char *id, const char *nom, const char *reg, const char *r, double t,
                int iv, int eq, int ve, int pop, double la, double lo) {
        Zone x; x.id = id; x.nom = nom; x.region = reg; x.risque = r; x.temps = t;
        x.interventions = iv; x.equipes = eq; x.vehicules = ve; x.population = pop; x.lat = la; x.lon = lo;
        return x;
    };
    m_zones = {
        z("Z-001", "Médina de Tunis",           "Tunis",             "Élevé",  8.6, 52, 2, 3, 95000, 36.7985, 10.1700),
        z("Z-002", "La Goulette",               "Tunis",             "Moyen",  9.8, 21, 1, 2, 62000, 36.8180, 10.3050),
        z("Z-003", "Lac de Tunis",              "Tunis",             "Moyen", 10.2, 17, 1, 2, 41000, 36.8330, 10.2350),
        z("Z-004", "Carthage",                  "Tunis",             "Faible", 7.4,  9, 1, 1, 21000, 36.8528, 10.3233),
        z("Z-005", "La Marsa",                  "La Marsa",          "Moyen", 11.4, 24, 1, 2, 92000, 36.8782, 10.3247),
        z("Z-006", "Tunis Centre",              "Tunis",             "Élevé",  7.9, 61, 2, 3, 110000, 36.8065, 10.1815),
        z("Z-007", "Ariana",                    "Ariana",            "Moyen", 10.9, 26, 1, 2, 114000, 36.8665, 10.1647),
        z("Z-008", "Ben Arous",                 "Ben Arous",         "Élevé", 13.7, 38, 2, 2, 88000, 36.7531, 10.2189),
        z("Z-009", "Hammam Lif",                "Ben Arous",         "Faible", 8.1, 11, 1, 1, 45000, 36.7292, 10.3345),
        z("Z-010", "Zone industrielle de Radès","Radès / Ben Arous", "Élevé", 14.5, 44, 1, 2, 70000, 36.7686, 10.2750),
    };
    QSettings settings("FireStation", "Fire Station");
    m_seuil = settings.value("seuilAlerteMinutes", seuil).toDouble();
    // Application integree : la zone utilise la connexion Oracle commune (deja ouverte au demarrage)
    m_oracle = QSqlDatabase::database().isOpen();
    if (m_oracle) {
        m_zones.clear();
        loadOracle();
    } else {
        load();
    }
}

static QString historicalRisk(int count, double delay, int population, int personnel, double seuil, QStringList *details = nullptr)
{
    const int frequency = count >= 40 ? 2 : count >= 20 ? 1 : 0;
    const int timePoints = delay > seuil ? 2 : 0;
    const int popPoints = population >= 75000 ? 1 : 0;
    const int staffPoints = personnel == 0 ? 1 : 0;
    const int score = frequency + timePoints + popPoints + staffPoints;
    if (details) {
        const QLocale fr(QLocale::French);
        *details << QString("Interventions : %1 (+%2)").arg(count).arg(frequency)
                 << QString("Délai : %1 min / seuil %2 min (+%3)").arg(fr.toString(delay,'f',1), fr.toString(seuil,'f',1)).arg(timePoints)
                 << QString("Population : %1 (+%2)").arg(fr.toString(population)).arg(popPoints)
                 << QString("Employés liés : %1 (+%2)").arg(personnel).arg(staffPoints)
                 << QString("Score : %1/6 · moyen dès 2, élevé dès 4").arg(score);
    }
    return score >= 4 ? "Élevé" : score >= 2 ? "Moyen" : "Faible";
}

void ZoneStore::setSeuilActuel(double minutes)
{
    m_seuil = qBound(1.0, minutes, 120.0);
    QSettings settings("FireStation", "Fire Station");
    settings.setValue("seuilAlerteMinutes", m_seuil);
    for (Zone &z : m_zones)
        if (z.risqueHistorique)
            z.risque = historicalRisk(z.interventions, z.temps, z.population, z.employes, m_seuil);
    emit changed();
}

void ZoneStore::load()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/zones.json";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray()) return;
    QList<Zone> loaded;
    for (const QJsonValue &value : doc.array()) {
        const QJsonObject o = value.toObject();
        Zone z;
        z.id = o.value("id").toString(); z.nom = o.value("nom").toString();
        z.region = o.value("region").toString(); z.risque = o.value("risque").toString();
        z.temps = o.value("temps").toDouble(); z.superficie = o.value("superficie").toDouble();
        z.interventions = o.value("interventions").toInt(); z.equipes = o.value("equipes").toInt();
        z.employes = o.value("employes").toInt(); z.risqueSaisi = o.value("risqueSaisi").toString();
        z.vehicules = o.value("vehicules").toInt(); z.population = o.value("population").toInt();
        z.lat = o.value("lat").toDouble(36.8); z.lon = o.value("lon").toDouble(10.18);
        z.risqueHistorique = !z.risqueSaisi.isEmpty() && z.interventions > 0;
        if (z.risqueHistorique) z.risque = historicalRisk(z.interventions, z.temps, z.population, z.employes, m_seuil);
        if (!z.id.isEmpty() && !z.nom.isEmpty()) loaded.append(z);
    }
    m_zones = loaded;
}

bool ZoneStore::persist() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!QDir().mkpath(dir)) return false;
    QJsonArray array;
    for (const Zone &z : m_zones) {
        QJsonObject o;
        o.insert("id", z.id); o.insert("nom", z.nom); o.insert("region", z.region); o.insert("risque", z.risque);
        o.insert("temps", z.temps); o.insert("superficie", z.superficie); o.insert("interventions", z.interventions);
        o.insert("risqueSaisi", z.risqueSaisi); o.insert("employes", z.employes);
        o.insert("equipes", z.equipes); o.insert("vehicules", z.vehicules); o.insert("population", z.population);
        o.insert("lat", z.lat); o.insert("lon", z.lon); array.append(o);
    }
    QSaveFile file(dir + "/zones.json");
    const QByteArray data = QJsonDocument(array).toJson();
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}
const Zone *ZoneStore::find(const QString &id) const
{
    for (const Zone &z : m_zones) if (z.id == id) return &z;
    return nullptr;
}
QString ZoneStore::nextId() const
{
    int mx = 0;
    for (const Zone &z : m_zones) mx = std::max(mx, z.id.mid(2).toInt());
    return QString("Z-%1").arg(mx + 1, 3, 10, QChar('0'));
}
bool ZoneStore::loadOracle()
{
    // Connexion commune firestation_equipe (ouverte une seule fois dans main.cpp)
    m_db = QSqlDatabase::database();
    if (!m_db.isOpen()) {
        QMessageBox::critical(nullptr, "Connexion Oracle", "La base commune firestation_equipe n'est pas ouverte.");
        return false;
    }

    QSqlQuery query(m_db);
    if (!query.exec(
            "SELECT z.id_zone,z.nom,z.region_quartier,z.niveau_risque,z.temps_intervention_moyen,"
            "z.superficie,z.population FROM zone_couverture z ORDER BY z.id_zone")) {
        QMessageBox::critical(nullptr, "Lecture Oracle", query.lastError().text());
        return false;
    }
    QSettings settings("FireStation", "Fire Station");
    QList<Zone> zones;
    while (query.next()) {
        Zone z;
        z.id = QString("Z-%1").arg(query.value(0).toLongLong(), 3, 10, QChar('0'));
        z.nom = query.value(1).toString();
        z.region = query.value(2).toString();
        z.risque = query.value(3).toString().trimmed().toLower().normalized(QString::NormalizationForm_D);
        z.risque.remove(QRegularExpression("[\\p{M}]"));
        z.risque = z.risque == "eleve" ? "Élevé" : z.risque == "moyen" ? "Moyen" : "Faible";
        z.risqueSaisi = z.risque;
        z.temps = query.value(4).toDouble();
        z.superficie = query.value(5).toDouble();
        z.population = query.value(6).toInt();
        const auto counts = settings.value(locationKey(z.id) + "/effectifs").toMap();
        z.interventions = counts.value("interventions").toInt();
        z.employes = counts.value("employes").toInt();
        z.vehicules = counts.value("vehicules").toInt();
        const auto point = settings.value(locationKey(z.id));
        z.geolocalisee = point.isValid();
        if (z.geolocalisee) {
            z.lat = point.toPointF().x();
            z.lon = point.toPointF().y();
        }
        z.risqueHistorique = z.interventions > 0;
        if (z.risqueHistorique)
            z.risque = historicalRisk(z.interventions, z.temps, z.population, z.employes, m_seuil);
        zones.append(z);
    }
    if (query.lastError().isValid()) {
        QMessageBox::critical(nullptr, "Lecture Oracle", query.lastError().text());
        return false;
    }
    m_zones = zones;
    return true;
}

bool ZoneStore::execOracle(const QString &sql, const QVariantList &values)
{
    QSqlQuery query(m_db);
    // Render typed values with the ODBC driver for the legacy Oracle XE client.
    const QStringList parts = sql.split('?');
    if (parts.size() != values.size() + 1) return false;
    QString statement = parts.first();
    for (int i = 0; i < values.size(); ++i) {
        QSqlField field(QString(), values[i].metaType());
        field.setValue(values[i]);
        statement += m_db.driver()->formatValue(field) + parts[i + 1];
    }
    if (m_db.isOpen() && query.exec(statement) && query.numRowsAffected() != 0) return true;
    const QString error = query.lastError().text();
    QMessageBox::warning(nullptr, "Enregistrement Oracle",
                         error.isEmpty() ? "Connexion indisponible ou zone introuvable." : error);
    return false;
}

static QVariantList zoneFields(const Zone &z)
{
    return {z.nom, z.region, z.superficie, z.population, z.risqueSaisi.isEmpty() ? z.risque : z.risqueSaisi, z.temps};
}

QString ZoneStore::locationKey(const QString &id) const
{
    // cle fixe : conserve les coordonnees deja enregistrees par le module Zones autonome
    return QStringLiteral("CoordonneesOracle/Driver={Oracle in XE};Dbq=//100.84.12.30:1521/XE;/firestation/") + id;
}

void ZoneStore::saveLocation(const Zone &z)
{
    QSettings settings("FireStation", "Fire Station");
    settings.setValue(locationKey(z.id), QPointF(z.lat, z.lon));
    settings.sync();
    if (settings.status() != QSettings::NoError)
        QMessageBox::warning(nullptr, "Carte", "Impossible d’enregistrer les coordonnées sur ce PC.");
}

bool ZoneStore::saveCounts(const Zone &z)
{
    QSettings settings("FireStation", "Fire Station");
    settings.setValue(locationKey(z.id) + "/effectifs", QVariantMap{
        {"interventions", z.interventions}, {"employes", z.employes}, {"vehicules", z.vehicules}});
    settings.sync();
    if (settings.status() == QSettings::NoError) return true;
    QMessageBox::warning(nullptr, "Saisie manuelle", "Impossible d’enregistrer les effectifs sur ce PC.");
    return false;
}

bool ZoneStore::ajouter(Zone &z)
{
    if (m_oracle) {
        QSqlQuery sequence(m_db);
        if (!m_db.isOpen() || !sequence.exec("SELECT seq_zone.NEXTVAL FROM dual") || !sequence.next()) {
            QMessageBox::warning(nullptr, "Nouvelle zone", "Identifiant Oracle indisponible. " + sequence.lastError().text());
            return false;
        }
        const qlonglong id = sequence.value(0).toLongLong();
        auto values = zoneFields(z);
        values.append(id);
        if (!execOracle("INSERT INTO zone_couverture (nom,region_quartier,superficie,population,niveau_risque,"
                        "temps_intervention_moyen,id_zone) VALUES (?,?,?,?,?,?,?)", values)) return false;
        z.id = QString("Z-%1").arg(id, 3, 10, QChar('0'));
        saveLocation(z);
        const bool saved = saveCounts(z);
        return refreshOracleAfterWrite() && saved;
    }
    m_zones.append(z);
    if (!persist()) {
        m_zones.removeLast();
        QMessageBox::warning(nullptr, "Zones", "Impossible d’enregistrer les zones sur le disque.");
        return false;
    }
    emit changed();
    return true;
}

bool ZoneStore::modifier(const Zone &z)
{
    if (m_oracle) {
        auto values = zoneFields(z);
        values.append(z.id.mid(2).toLongLong());
        const Zone *previous = find(z.id);
        if (!previous) return false;
        if (zoneFields(*previous) != zoneFields(z) && !execOracle("UPDATE zone_couverture SET nom=?,region_quartier=?,superficie=?,population=?,"
                        "niveau_risque=?,temps_intervention_moyen=? WHERE id_zone=?", values)) return false;
        if (z.geolocalisee) saveLocation(z);
        const bool saved = saveCounts(z);
        return refreshOracleAfterWrite() && saved;
    }
    for (Zone &zone : m_zones) {
        if (zone.id != z.id) continue;
        const Zone previous = zone;
        zone = z;
        if (!persist()) {
            zone = previous;
            QMessageBox::warning(nullptr, "Zones", "Impossible d’enregistrer les zones sur le disque.");
            return false;
        }
        emit changed();
        return true;
    }
    return false;
}

bool ZoneStore::supprimer(const QString &id)
{
    if (m_oracle) {
        if (!execOracle("DELETE FROM zone_couverture WHERE id_zone=?", {id.mid(2).toLongLong()})) return false;
        QSettings settings("FireStation", "Fire Station");
        settings.remove(locationKey(id));
        return refreshOracleAfterWrite();
    }
    for (int i = 0; i < m_zones.size(); ++i) {
        if (m_zones[i].id != id) continue;
        const Zone previous = m_zones.takeAt(i);
        if (!persist()) {
            m_zones.insert(i, previous);
            QMessageBox::warning(nullptr, "Zones", "Impossible d’enregistrer les zones sur le disque.");
            return false;
        }
        emit changed();
        return true;
    }
    return false;
}

bool ZoneStore::actualiser()
{
    if (!m_oracle || !loadOracle()) return false;
    emit changed();
    return true;
}

bool ZoneStore::refreshOracleAfterWrite()
{
    return actualiser();
}

// ============================================================
//  MapWidget : tuiles OpenStreetMap telechargees + dessin des zones
// ============================================================
static const double kPi = 3.14159265358979323846;
static const double kCaserneLat = 36.8000, kCaserneLon = 10.1800;
static QColor riskColor(const QString &r) { return QColor(r == "Élevé" ? "#d32f2f" : r == "Moyen" ? "#f59e0b" : "#2e9e5b"); }

MapWidget::MapWidget(QWidget *parent) : QWidget(parent), m_net(new QNetworkAccessManager(this))
{
    setMouseTracking(false);
    setCursor(Qt::OpenHandCursor);
    setMinimumSize(420, 300);
    auto mk = [this](const QString &t, int dz, int y) {
        auto *b = new QPushButton(t, this); b->setFixedSize(30, 30); b->move(0, y);
        b->setStyleSheet("background:white;border:1px solid #c9ccd3;border-radius:4px;font-size:16px;font-weight:bold;");
        connect(b, &QPushButton::clicked, this, [this, dz] { zoomAt(rect().center(), dz); });
        return b; };
    auto *p = mk("+", 1, 10); auto *m = mk("−", -1, 46);
    p->setProperty("zbtn", true); m->setProperty("zbtn", true);
}

QPointF MapWidget::toPx(double lat, double lon) const
{
    const double n = 256.0 * std::pow(2.0, m_zoom);
    auto wx = [&](double lo) { return (lo + 180.0) / 360.0 * n; };
    auto wy = [&](double la) { double r = la * kPi / 180.0; return (1.0 - std::asinh(std::tan(r)) / kPi) / 2.0 * n; };
    return QPointF(width() / 2.0 + wx(lon) - wx(m_lon), height() / 2.0 + wy(lat) - wy(m_lat));
}
QPointF MapWidget::toLL(const QPointF &px) const
{
    const double n = 256.0 * std::pow(2.0, m_zoom);
    const double cx = (m_lon + 180.0) / 360.0 * n;
    const double cy = (1.0 - std::asinh(std::tan(m_lat * kPi / 180.0)) / kPi) / 2.0 * n;
    const double x = cx + px.x() - width() / 2.0, y = cy + px.y() - height() / 2.0;
    const double lon = x / n * 360.0 - 180.0;
    const double lat = std::atan(std::sinh(kPi * (1.0 - 2.0 * y / n))) * 180.0 / kPi;
    return QPointF(lat, lon);                              // x = lat, y = lon
}

void MapWidget::setZones(const QList<Zone> &zones, const QString &sel, double seuil) { m_zones = zones; m_sel = sel; m_seuil = seuil; update(); }

void MapWidget::flyTo(double lat, double lon, int zoom) { m_lat = lat; m_lon = lon; m_zoom = qBound(3, zoom, 18); update(); }

QPixmap MapWidget::tile(int z, int x, int y)
{
    const int n = 1 << z;
    x = ((x % n) + n) % n;
    if (y < 0 || y >= n) return QPixmap();
    const QString key = QString("%1/%2/%3/%4").arg(m_fond).arg(z).arg(x).arg(y);
    auto it = m_cache.constFind(key);
    if (it != m_cache.constEnd()) return it.value();
    if (!m_pending.contains(key)) {
        m_pending.insert(key);
        QString url;
        if (m_fond == 1) url = QString("https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/%1/%2/%3").arg(z).arg(y).arg(x);
        else if (m_fond == 2) url = QString("https://a.tile.opentopomap.org/%1/%2/%3.png").arg(z).arg(x).arg(y);
        else url = QString("https://tile.openstreetmap.org/%1/%2/%3.png").arg(z).arg(x).arg(y);
        QNetworkRequest rq{QUrl(url)};
        rq.setRawHeader("User-Agent", "FireStationApp/1.0 (projet etudiant)");
        rq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply *r = m_net->get(rq);
        connect(r, &QNetworkReply::finished, this, [this, r, key] {
            r->deleteLater(); m_pending.remove(key);
            QPixmap pm;
            if (r->error() == QNetworkReply::NoError && pm.loadFromData(r->readAll())) {
                if (m_cache.size() > 600) m_cache.clear();
                m_cache.insert(key, pm); update();
            }
        });
    }
    return QPixmap();
}

int MapWidget::hit(const QPoint &p) const
{
    for (int i = m_zones.size() - 1; i >= 0; --i) {
        if (!m_zones[i].geolocalisee) continue;
        const QPointF c = toPx(m_zones[i].lat, m_zones[i].lon);
        if (std::hypot(c.x() - p.x(), c.y() - p.y()) <= 19) return i;
    }
    return -1;
}

void MapWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing); p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.fillRect(rect(), QColor("#e9e5dc"));

    // --- tuiles
    const double n = 256.0 * std::pow(2.0, m_zoom);
    const double cx = (m_lon + 180.0) / 360.0 * n;
    const double cy = (1.0 - std::asinh(std::tan(m_lat * kPi / 180.0)) / kPi) / 2.0 * n;
    const double x0 = cx - width() / 2.0, y0 = cy - height() / 2.0;
    for (int ty = int(std::floor(y0 / 256)); ty <= int(std::floor((y0 + height()) / 256)); ++ty)
        for (int tx = int(std::floor(x0 / 256)); tx <= int(std::floor((x0 + width()) / 256)); ++tx) {
            const QPixmap pm = tile(m_zoom, tx, ty);
            const QPointF pos(tx * 256 - x0, ty * 256 - y0);
            if (!pm.isNull()) p.drawPixmap(pos, pm);
        }

    // --- zones
    const double mpp = 156543.03392 * std::cos(m_lat * kPi / 180.0) / std::pow(2.0, m_zoom);   // metres / pixel
    for (const Zone &z : m_zones) {
        if (!z.geolocalisee) continue;
        const QPointF c = toPx(z.lat, z.lon);
        const QColor col = riskColor(z.risque);
        QColor fill = col; fill.setAlpha(55);
        QPen pen(col, z.sousCouverte(m_seuil) ? 3 : 1);
        if (z.sousCouverte(m_seuil)) pen.setStyle(Qt::DashLine);
        p.setPen(pen); p.setBrush(fill);
        const double r = 1800.0 / mpp; p.drawEllipse(c, r, r);
    }
    { // caserne
        const QPointF c = toPx(kCaserneLat, kCaserneLon);
        p.setPen(QPen(Qt::white, 3)); p.setBrush(QColor("#1d6fe8")); p.drawEllipse(c, 13, 13);
        p.setPen(Qt::white); p.setFont(QFont(font().family(), 11, QFont::Bold)); p.drawText(QRectF(c.x() - 13, c.y() - 13, 26, 26), Qt::AlignCenter, "⌂");
    }
    for (const Zone &z : m_zones) {
        if (!z.geolocalisee) continue;
        const QPointF c = toPx(z.lat, z.lon);
        if (z.id == m_sel) { p.setPen(QPen(QColor("#1d4ed8"), 3)); p.setBrush(Qt::NoBrush); p.drawEllipse(c, 21, 21); }
        p.setPen(QPen(Qt::white, 3)); p.setBrush(riskColor(z.risque)); p.drawEllipse(c, 17, 17);
        p.setPen(Qt::white); p.setFont(QFont(font().family(), 11, QFont::Bold));
        p.drawText(QRectF(c.x() - 17, c.y() - 17, 34, 34), Qt::AlignCenter, z.risque == "Faible" ? "✔" : z.risque == "Moyen" ? "⚠" : "🔥");
        QFont f(font().family(), 8, QFont::Bold); p.setFont(f);
        const QRectF lr(c.x() - 24, c.y() + 18, 48, 15);
        p.setPen(Qt::NoPen); p.setBrush(QColor("#333")); p.drawRoundedRect(lr, 7, 7);
        p.setPen(Qt::white); p.drawText(lr, Qt::AlignCenter, z.id);
    }
    if (m_tempOn) {                                         // repere de la nouvelle position
        const QPointF c = toPx(m_tempLat, m_tempLon);
        p.setPen(QPen(Qt::white, 2)); p.setBrush(QColor("#1d4ed8")); p.drawEllipse(c, 9, 9);
        p.setPen(QPen(QColor("#1d4ed8"), 2)); p.drawLine(c + QPointF(-16, 0), c + QPointF(16, 0)); p.drawLine(c + QPointF(0, -16), c + QPointF(0, 16));
    }

    // --- bulle d'information de la zone selectionnee
    for (const Zone &z : m_zones) {
        if (z.id != m_sel) continue;
        if (!z.geolocalisee) continue;
        const QPointF c = toPx(z.lat, z.lon);
        QFont fb(font().family(), 9, QFont::Bold), fn(font().family(), 8);
        QStringList lines{z.id + " · " + z.region};
        if (z.risqueHistorique) {
            historicalRisk(z.interventions, z.temps, z.population, z.employes, m_seuil, &lines);
            lines << QString("Véhicules liés : %1").arg(z.vehicules);
        } else {
            lines << "Niveau renseigné dans la fiche de zone"
                  << QString("Interventions : %1 · Employés : %2 · Véhicules : %3").arg(z.interventions).arg(z.employes).arg(z.vehicules)
                  << QString("Délai : %1 min / seuil %2 min").arg(z.temps).arg(m_seuil)
                  << QString("Population : %1").arg(QLocale(QLocale::French).toString(z.population));
        }
        const int w = qMin(width()-12, 320), h = 36 + 16 * lines.size();
        QRectF box(qBound(6.0, c.x()-w/2, double(width()-w-6)),
                   qBound(6.0, c.y()-h-22, double(height()-h-6)), w, h);
        p.setPen(QPen(QColor("#cfd1d8"), 1)); p.setBrush(Qt::white); p.drawRoundedRect(box, 6, 6);
        p.setPen(QColor("#222")); p.setFont(fb); p.drawText(QPointF(box.left() + 10, box.top() + 20), p.fontMetrics().elidedText(z.nom, Qt::ElideRight, w - 85));
        const QRectF bd(box.right() - 62, box.top() + 7, 54, 18);
        p.setPen(Qt::NoPen); p.setBrush(riskColor(z.risque)); p.drawRoundedRect(bd, 9, 9);
        p.setPen(Qt::white); p.setFont(fn); p.drawText(bd, Qt::AlignCenter, z.risque);
        p.setPen(QColor("#555")); for (int i = 0; i < lines.size(); ++i) p.drawText(QPointF(box.left() + 10, box.top() + 40 + i * 16), lines[i]);
    }

    // --- echelle + attribution
    const double nice[] = {50000, 20000, 10000, 5000, 2000, 1000, 500, 200, 100, 50};
    double len = 100; for (double v : nice) if (v / mpp < 160) { len = v; break; }
    const double px = len / mpp, bx = 14, by = height() - 18;
    p.setPen(QPen(QColor("#222"), 2)); p.drawLine(QPointF(bx, by), QPointF(bx + px, by));
    p.drawLine(QPointF(bx, by - 4), QPointF(bx, by)); p.drawLine(QPointF(bx + px, by - 4), QPointF(bx + px, by));
    p.setFont(QFont(font().family(), 8)); p.drawText(QPointF(bx, by - 6), len >= 1000 ? QString::number(len / 1000) + " km" : QString::number(len) + " m");
    const QString att = m_fond == 1 ? "Imagery © Esri" : m_fond == 2 ? "© OpenStreetMap, SRTM | © OpenTopoMap" : "© OpenStreetMap contributors";
    p.setPen(QColor("#333")); p.setFont(QFont(font().family(), 7));
    const QRectF ar(width() - 230, height() - 16, 226, 14);
    p.fillRect(ar.adjusted(60, 0, 4, 2), QColor(255, 255, 255, 190));
    p.drawText(ar, Qt::AlignRight | Qt::AlignVCenter, att);
}

void MapWidget::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    m_press = m_last = e->pos(); m_moved = false;
    const int i = hit(e->pos());
    m_dragIdx = (m_drag && i >= 0) ? i : -1;
    m_panning = (m_dragIdx < 0);
    if (m_panning) setCursor(Qt::ClosedHandCursor);
}
void MapWidget::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton)) return;
    if ((e->pos() - m_press).manhattanLength() > 4) m_moved = true;
    if (m_dragIdx >= 0 && m_moved) {
        const QPointF ll = toLL(e->pos()); m_zones[m_dragIdx].lat = ll.x(); m_zones[m_dragIdx].lon = ll.y(); update();
    } else if (m_panning) {
        const QPointF a = toLL(m_last), b = toLL(e->pos());
        m_lat -= b.x() - a.x(); m_lon -= b.y() - a.y(); update();
    }
    m_last = e->pos();
}
void MapWidget::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    setCursor(Qt::OpenHandCursor);
    if (m_dragIdx >= 0 && m_moved) {
        emit zoneMoved(m_zones[m_dragIdx].id, m_zones[m_dragIdx].lat, m_zones[m_dragIdx].lon);
    } else if (!m_moved) {
        const int i = hit(e->pos());
        if (i >= 0) emit zoneClicked(m_zones[i].id);
        else { const QPointF ll = toLL(e->pos()); emit mapClicked(ll.x(), ll.y()); }
    }
    m_dragIdx = -1; m_panning = false;
}
void MapWidget::wheelEvent(QWheelEvent *e) { zoomAt(e->position().toPoint(), e->angleDelta().y() > 0 ? 1 : -1); }

void MapWidget::zoomAt(const QPoint &p, int dz)
{
    const int nz = qBound(3, m_zoom + dz, 18);
    if (nz == m_zoom) return;
    const QPointF before = toLL(p);
    m_zoom = nz;
    const QPointF after = toLL(p);
    m_lat += before.x() - after.x(); m_lon += before.y() - after.y();
    update();
}

// ============================================================
//  ZoneCard
// ============================================================
static QString badgeColor(const QString &r) { return r == "Élevé" ? "#d32f2f" : r == "Moyen" ? "#f59e0b" : "#2e9e5b"; }

ZoneCard::ZoneCard(ZoneStore *store, QWidget *parent) : QFrame(parent), m_store(store)
{
    setObjectName("card");
    buildUi();
    connect(m_store, &ZoneStore::changed, this, [this] { refreshFilters(); refreshMap(); if (m_views->currentIndex() == 1) refreshStatistics(); });
    refreshFilters();
    refreshMap();
}

class RiskRing final : public QWidget {
    const QStringList levels{"Élevé","Moyen","Faible"};
    QList<qint64> counts{0,0,0};
    qint64 total = 0;
    QString unit;
    const QLocale fr{QLocale::French};
public:
    void setValues(const QList<Zone> &zones, bool interventions) {
        counts = {0,0,0};
        total = 0;
        unit = interventions ? "intervention" : "zone";
        for (const Zone &z : zones) {
            const int index = levels.indexOf(z.risque);
            if (index < 0) continue;
            const int value = interventions ? z.interventions : 1;
            counts[index] += value;
            total += value;
        }
        QStringList description;
        for (int i = 0; i < 3; ++i)
            description << levels[i] + " " + fr.toString(counts[i]);
        setAccessibleName(unit + "s par risque, " + description.join(", "));
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF ring(14,19,114,114);
        p.setPen(QPen(QColor("#edf0f4"),18));
        p.drawEllipse(ring);
        int start = 0;
        qint64 cumulative = 0;
        const int left = qMax(160,width()/3);
        for (int i = 0; i < 3; ++i) {
            cumulative += counts[i];
            // Qt measures angles in sixteenths of a degree.
            const int end = total ? qRound(360*16.0*cumulative/total) : 0;
            const QColor color = riskColor(levels[i]);
            p.setPen(QPen(color,18,Qt::SolidLine,Qt::FlatCap));
            p.drawArc(ring,90*16-start,start-end);
            start = end;
            const int y = 38+i*38;
            p.fillRect(left,y-5,11,11,color);
            p.setPen(QColor("#233044"));
            p.drawText(QRect(left+22,y-15,70,30),Qt::AlignVCenter,levels[i]);
            const QString share = total ? fr.toString(100.0*counts[i]/total,'f',1)+" %" : "—";
            p.drawText(QRect(left+92,y-15,width()-left-100,30),Qt::AlignRight|Qt::AlignVCenter,
                       fr.toString(counts[i])+"     ·     "+share);
        }
        QFont number = font();
        number.setBold(true);
        number.setPixelSize(25);
        const QString label = fr.toString(total);
        while (number.pixelSize()>9 && QFontMetrics(number).horizontalAdvance(label)>90)
            number.setPixelSize(number.pixelSize()-1);
        p.setFont(number);
        p.drawText(ring.translated(0,-10),Qt::AlignCenter,label);
        p.setFont(font());
        p.drawText(ring.translated(0,14),Qt::AlignCenter,total>1 ? unit+"s" : unit);
    }
};

class InterventionBar final : public QPushButton {
    QString name, value;
    double fraction;
    QColor color;
public:
    InterventionBar(const Zone &z, int maximum)
        : name(z.nom), value(QLocale(QLocale::French).toString(z.interventions)),
          fraction(maximum ? double(z.interventions)/maximum : 0), color(riskColor(z.risque)) {
        setFixedHeight(36);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        const QString detail = z.id+" · "+name+" · "+value+" intervention(s) · Risque "+z.risque;
        setAccessibleName(detail);
        setToolTip(detail+"\nAfficher sur la carte");
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(),underMouse() || hasFocus() ? QColor("#eaf2ff") : QColor("#ffffff"));
        const int left = qBound(125,width()/3,260);
        const int span = qMax(0,width()-left-104);
        p.setPen(QColor("#233044"));
        p.drawText(QRect(6,0,left-15,height()),Qt::AlignVCenter,
                   fontMetrics().elidedText(name,Qt::ElideRight,left-15));
        p.drawText(QRect(left+span,0,96,height()),Qt::AlignRight|Qt::AlignVCenter,value);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        if (fraction>0) p.drawRoundedRect(QRectF(left,10,qMax(1.0,span*fraction),16),3,3);
    }
};

void ZoneCard::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    m_views = new QStackedWidget;
    outer->addWidget(m_views);
    auto *mapPage = new QWidget;
    m_views->addWidget(mapPage);
    connect(m_views, &QStackedWidget::currentChanged, this, [mapPage](int page) {
        mapPage->setSizePolicy(page == 0 ? QSizePolicy::Preferred : QSizePolicy::Ignored,
                               QSizePolicy::Preferred);
    });
    auto *root = new QVBoxLayout(mapPage);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(8);

    // --- en-tete + filtres
    auto *head = new QHBoxLayout;
    auto *tt = new QVBoxLayout;
    auto *title = new QLabel("Carte des zones à risque"); title->setObjectName("cardTitle");
    auto *sub = new QLabel("Visualisez les zones sensibles et planifiez les interventions"); sub->setObjectName("muted");
    tt->addWidget(title); tt->addWidget(sub);
    head->addLayout(tt, 1);
    m_region = new QComboBox; m_niveau = new QComboBox; m_niveau->addItems({"Tous", "Élevé", "Moyen", "Faible"});
    m_seuilAlerte = new QDoubleSpinBox; m_seuilAlerte->setRange(1, 120); m_seuilAlerte->setDecimals(1); m_seuilAlerte->setSuffix(" min"); m_seuilAlerte->setValue(m_store->seuilActuel());
    auto mk = [](const QString &t, QWidget *w) { auto *v = new QVBoxLayout; v->setSpacing(1);
        auto *l = new QLabel(t); l->setObjectName("muted"); v->addWidget(l); v->addWidget(w); return v; };
    head->addLayout(mk("Région / quartier", m_region));
    head->addLayout(mk("Niveau de risque", m_niveau));
    head->addLayout(mk("Seuil d’alerte", m_seuilAlerte));
    auto *pos = new QPushButton("◉ Ma position"); pos->setObjectName("tool");
    head->addWidget(pos, 0, Qt::AlignBottom);
    root->addLayout(head);

    // --- barre CRUD
    auto *bar = new QHBoxLayout; bar->setSpacing(6);
    auto tool = [&](const QString &t) { auto *b = new QPushButton(t); b->setObjectName("tool"); b->setCursor(Qt::PointingHandCursor); bar->addWidget(b); return b; };
    m_bAdd = tool("＋ Nouvelle zone");
    m_bPlace = tool("➚ Placer sur la carte");
    m_bMove = tool("✥ Déplacer");
    m_bEdit = tool("✎ Modifier");
    m_bDel = tool("🗑 Supprimer");
    m_bMove->setCheckable(true); m_bPlace->setCheckable(true);
    auto *statistics = tool("Statistiques");
    connect(statistics, &QPushButton::clicked, this, &ZoneCard::showStatistics);
    bar->addStretch(1);
    m_fond = new QComboBox; m_fond->addItems({"🗺 Plan", "🛰 Satellite", "⛰ Relief"});
    bar->addWidget(m_fond);
    root->addLayout(bar);

    m_hint = new QLabel; m_hint->setObjectName("hint"); m_hint->hide(); m_hint->setWordWrap(true);
    root->addWidget(m_hint);

    // --- carte + panneau integre
    auto *body = new QHBoxLayout; body->setSpacing(10);
    m_map = new MapWidget;
    body->addWidget(m_map, 1);

    m_panel = new QFrame; m_panel->setObjectName("panel"); m_panel->setFixedWidth(370); m_panel->hide();
    m_panel->setStyleSheet("QFrame#panel{background:#ffffff;border:1px solid #d9dee8;color:#202124;}");
    auto *pv = new QVBoxLayout(m_panel); pv->setContentsMargins(12, 10, 12, 10);
    m_pages = new QStackedWidget; pv->addWidget(m_pages);

    // page 0 : formulaire ajouter / modifier
    auto *fp = new QWidget; fp->setStyleSheet("background:#ffffff;color:#202124;");
    auto *fv = new QVBoxLayout(fp); fv->setContentsMargins(0, 0, 0, 0); fv->setSpacing(8);
    m_formTitle = new QLabel; m_formTitle->setObjectName("cardTitle");
    m_formTitle->setStyleSheet("color:#202124;background:transparent;font-size:15px;font-weight:700;");
    fv->addWidget(m_formTitle);
    auto *fl = new QFormLayout; fl->setLabelAlignment(Qt::AlignLeft); fl->setVerticalSpacing(5);
    m_nom = new QLineEdit; m_nom->setPlaceholderText("Nom de la zone");
    m_fRegion = new QComboBox; m_fRegion->setEditable(true);
    m_fRegion->addItems({"Tunis", "Ben Arous", "Ariana", "Manouba", "La Marsa", "Radès / Ben Arous"});
    m_fRisque = new QComboBox; m_fRisque->addItems({"Élevé", "Moyen", "Faible"});
    auto *calcRisk = new QPushButton("Calculer"); calcRisk->setObjectName("tool");
    calcRisk->setToolTip("Calcul selon le délai, les interventions, la population et les employés liés.");
    m_fTemps = new QDoubleSpinBox; m_fTemps->setRange(0, 120); m_fTemps->setDecimals(1); m_fTemps->setSuffix(" min");
    m_fSurface = new QDoubleSpinBox; m_fSurface->setRange(0, 100000); m_fSurface->setDecimals(2); m_fSurface->setSuffix(" km²");
    m_fInterv = new QSpinBox; m_fInterv->setRange(0, 9999);
    m_fEquipes = new QSpinBox; m_fEquipes->setRange(0, 99);
    m_fVeh = new QSpinBox; m_fVeh->setRange(0, 99);
    m_fPop = new QSpinBox; m_fPop->setRange(0, 5000000); m_fPop->setSingleStep(1000);
    m_fLat = new QDoubleSpinBox; m_fLat->setRange(-90, 90); m_fLat->setDecimals(5);
    m_fLon = new QDoubleSpinBox; m_fLon->setRange(-180, 180); m_fLon->setDecimals(5);
    const QString inputStyle = "color:#202124;background:#ffffff;border:1px solid #aeb4bf;border-radius:5px;padding:6px 8px;selection-background-color:#2563eb;selection-color:white;";
    for (QSpinBox *field : {m_fInterv, m_fEquipes, m_fVeh}) {
        field->setRange(0, std::numeric_limits<int>::max());
        field->setToolTip("Nombre saisi manuellement et enregistré sur ce PC.");
    }
    const QList<QWidget *> inputs = {m_nom, m_fRegion, m_fRisque, m_fTemps, m_fSurface, m_fInterv, m_fEquipes, m_fVeh, m_fPop, m_fLat, m_fLon};
    for (QWidget *input : inputs) {
        input->setStyleSheet(inputStyle);
        input->setMinimumHeight(34);
    }
    auto *riskRow = new QWidget; auto *riskLayout = new QHBoxLayout(riskRow); riskLayout->setContentsMargins(0, 0, 0, 0); riskLayout->setSpacing(6);
    riskLayout->addWidget(m_fRisque, 1); riskLayout->addWidget(calcRisk);
    fl->addRow("Nom", m_nom); fl->addRow("Région / quartier", m_fRegion); fl->addRow("Superficie", m_fSurface); fl->addRow("Niveau de risque", riskRow);
    fl->addRow("Temps moyen", m_fTemps); fl->addRow("Interventions", m_fInterv);
    fl->addRow("Employés liés", m_fEquipes); fl->addRow("Véhicules", m_fVeh); fl->addRow("Population", m_fPop);
    fl->addRow("Latitude", m_fLat); fl->addRow("Longitude", m_fLon);
    auto *tip = new QLabel("Astuce : cliquez sur la carte pour remplir latitude / longitude."); tip->setObjectName("muted"); tip->setWordWrap(true);
    tip->setStyleSheet("color:#667085;background:transparent;");
    auto *formFields = new QWidget; formFields->setStyleSheet("background:#ffffff;color:#202124;");
    auto *fieldsLayout = new QVBoxLayout(formFields); fieldsLayout->setContentsMargins(2, 2, 8, 8); fieldsLayout->setSpacing(10);
    fieldsLayout->addLayout(fl); fieldsLayout->addWidget(tip); fieldsLayout->addStretch(1);
    auto *formScroll = new QScrollArea;
    formScroll->setWidgetResizable(true);
    formScroll->setFrameShape(QFrame::NoFrame);
    formScroll->setStyleSheet("QScrollArea{background:#ffffff;border:none;}");
    formScroll->viewport()->setStyleSheet("background:#ffffff;");
    formScroll->setWidget(formFields);
    fv->addWidget(formScroll, 1);
    auto *fb = new QHBoxLayout;
    auto *ok = new QPushButton("Enregistrer"); ok->setObjectName("primary");
    auto *ko = new QPushButton("Annuler"); ko->setObjectName("tool");
    ok->setMinimumHeight(40); ko->setMinimumHeight(40);
    fb->addWidget(ok); fb->addWidget(ko); fv->addLayout(fb);
    m_pages->addWidget(fp);

    // page 1 : confirmation suppression
    auto *dp = new QWidget; auto *dv = new QVBoxLayout(dp); dv->setContentsMargins(0, 0, 0, 0);
    auto *dt = new QLabel("Supprimer la zone"); dt->setObjectName("cardTitle");
    m_confirmText = new QLabel; m_confirmText->setWordWrap(true);
    dv->addWidget(dt); dv->addWidget(m_confirmText); dv->addStretch(1);
    auto *db = new QHBoxLayout;
    auto *dok = new QPushButton("Supprimer"); dok->setObjectName("primary");
    auto *dko = new QPushButton("Annuler"); dko->setObjectName("tool");
    db->addWidget(dok); db->addWidget(dko); dv->addLayout(db);
    m_pages->addWidget(dp);

    auto *statsPage = new QWidget;
    m_views->addWidget(statsPage);
    auto *stats = new QVBoxLayout(statsPage);
    stats->setContentsMargins(18,14,18,14);
    stats->setSpacing(12);
    auto *header = new QHBoxLayout;
    auto *heading = new QLabel("Statistiques des zones");
    heading->setStyleSheet("font-size:18px;font-weight:700;color:#172438;");
    header->addWidget(heading,1);
    m_statsRegion = new QComboBox;
    m_statsRegion->setAccessibleName("Région des statistiques");
    m_statsRegion->setMaximumWidth(190);
    header->addWidget(m_statsRegion);
    auto *back = new QPushButton("Retour à la carte");
    back->setObjectName("tool");
    header->addWidget(back);
    stats->addLayout(header);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget;
    content->setStyleSheet("QWidget#chartBody{background:white;} QLabel{color:#26354a;}");
    content->setObjectName("chartBody");
    scroll->setWidget(content);
    stats->addWidget(scroll,1);
    auto *plots = new QVBoxLayout(content);
    plots->setContentsMargins(0,0,10,6);
    plots->setSpacing(10);
    auto *metrics = new QHBoxLayout;
    auto metric = [metrics](QLabel *caption, const QString &color) {
        auto *box = new QFrame;
        box->setObjectName("metric");
        box->setStyleSheet("QFrame#metric{background:#f4f6fa;border-radius:8px;}");
        auto *layout = new QVBoxLayout(box);
        layout->setSpacing(2);
        auto *number = new QLabel;
        number->setStyleSheet("font-size:21px;font-weight:700;color:" + color);
        layout->addWidget(caption);
        layout->addWidget(number);
        metrics->addWidget(box,1);
        return number;
    };
    m_total = metric(new QLabel("Interventions"), "#172438");
    m_delay = metric(new QLabel("Délai moyen des zones"), "#172438");
    m_alertCaption = new QLabel;
    m_alertCount = metric(m_alertCaption, "#b42330");
    m_alertCount->setToolTip("Zones sous-couvertes sur le nombre total de zones sélectionnées");
    plots->addLayout(metrics);
    auto *distribution = new QHBoxLayout;
    auto *riskTitle = new QLabel("Répartition par niveau de risque");
    riskTitle->setObjectName("cardTitle");
    distribution->addWidget(riskTitle,1);
    m_statsMetric = new QComboBox;
    m_statsMetric->addItems({"Nombre de zones", "Nombre d’interventions"});
    m_statsMetric->setAccessibleName("Mesure du graphique par risque");
    distribution->addWidget(m_statsMetric);
    plots->addLayout(distribution);
    m_ring = new RiskRing;
    m_ring->setFixedHeight(152);
    plots->addWidget(m_ring);
    auto *ranking = new QLabel("Interventions par zone");
    ranking->setObjectName("cardTitle");
    plots->addWidget(ranking);
    plots->addWidget(new QLabel("Sélectionnez une zone pour la retrouver sur la carte."));
    m_bars = new QVBoxLayout;
    m_bars->setSpacing(1);
    plots->addLayout(m_bars,1);
    connect(back, &QPushButton::clicked, this, [this] { m_views->setCurrentIndex(0); });
    connect(m_statsRegion, &QComboBox::currentIndexChanged, this, &ZoneCard::refreshStatistics);
    connect(m_statsMetric, &QComboBox::currentIndexChanged, this, &ZoneCard::refreshStatistics);
    body->addWidget(m_panel);
    root->addLayout(body, 1);

    // --- connexions
    connect(m_map, &MapWidget::zoneClicked, this, [this](const QString &id) {
        m_sel = id; emit zoneSelected(id);
        if (m_form == Edit) fillForm(*m_store->find(m_sel));
        if (m_form == Delete) openForm(Delete);
        refreshMap(); });
    connect(m_map, &MapWidget::zoneMoved, this, [this](const QString &id, double la, double lo) {
        if (const Zone *p = m_store->find(id)) { Zone z = *p; z.lat = la; z.lon = lo; z.geolocalisee = true; if (!m_store->modifier(z)) return; hint(QString("Zone %1 déplacée.").arg(z.id)); } });
    connect(m_map, &MapWidget::mapClicked, this, [this](double la, double lo) {
        if (m_form == Add || m_form == Edit) { m_fLat->setValue(la); m_fLon->setValue(lo); m_map->setTemp(true, la, lo); }
        else if (m_mode == Place) {
            if (const Zone *p = m_store->find(m_sel)) { Zone z = *p; z.lat = la; z.lon = lo; z.geolocalisee = true; if (!m_store->modifier(z)) return;
                setMode(Idle); hint(QString("Zone %1 placée sur la carte.").arg(z.id)); } } });
    connect(m_region, &QComboBox::currentTextChanged, this, [this] { refreshMap(); });
    connect(m_niveau, &QComboBox::currentTextChanged, this, [this] { refreshMap(); });
    connect(m_seuilAlerte, QOverload<double>::of(&QDoubleSpinBox::valueChanged), m_store, &ZoneStore::setSeuilActuel);
    connect(m_fond, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int i) { m_map->setFond(i); });
    connect(pos, &QPushButton::clicked, this, [this] { m_map->locate(); });

    connect(m_bAdd, &QPushButton::clicked, this, [this] { startAdd(); });
    connect(m_bEdit, &QPushButton::clicked, this, [this] { if (needSelection()) openForm(Edit); });
    connect(m_bDel, &QPushButton::clicked, this, [this] { if (needSelection()) openForm(Delete); });
    connect(m_bPlace, &QPushButton::clicked, this, [this](bool on) {
        if (on && m_form == None && !needSelection()) { m_bPlace->setChecked(false); return; }
        setMode(on ? Place : Idle); });
    connect(m_bMove, &QPushButton::clicked, this, [this](bool on) {
        if (on && !needSelection()) { m_bMove->setChecked(false); return; }
        setMode(on ? Move : Idle); });
    connect(ok, &QPushButton::clicked, this, &ZoneCard::saveForm);
    connect(calcRisk, &QPushButton::clicked, this, [this] {
        m_fRisque->setCurrentText(historicalRisk(m_fInterv->value(), m_fTemps->value(),
            m_fPop->value(), m_fEquipes->value(), m_store->seuilActuel()));
    });
    connect(ko, &QPushButton::clicked, this, &ZoneCard::closeForm);
    connect(dko, &QPushButton::clicked, this, &ZoneCard::closeForm);
    connect(dok, &QPushButton::clicked, this, [this] {
        const QString id = m_sel;
        if (!m_store->supprimer(id)) return;
        m_sel.clear(); closeForm();
        hint("Zone " + id + " supprimée."); });
}

void ZoneCard::hint(const QString &text, bool warn)
{
    m_hint->setProperty("warn", warn);
    m_hint->style()->unpolish(m_hint); m_hint->style()->polish(m_hint);
    m_hint->setText(text); m_hint->setVisible(!text.isEmpty());
}

bool ZoneCard::needSelection()
{
    if (m_store->find(m_sel)) return true;
    hint("Sélectionnez d'abord une zone en cliquant sur son marqueur sur la carte.", true);
    return false;
}

void ZoneCard::refreshFilters()
{
    const QString cur = m_region->currentText();
    QSignalBlocker b(m_region);
    m_region->clear(); m_region->addItem("Toutes");
    QStringList regs;
    for (const Zone &z : m_store->all()) if (!regs.contains(z.region)) regs << z.region;
    regs.sort(); m_region->addItems(regs);
    int i = m_region->findText(cur); m_region->setCurrentIndex(i < 0 ? 0 : i);
}

void ZoneCard::resetFilters() { m_region->setCurrentIndex(0); m_niveau->setCurrentIndex(0); }

void ZoneCard::showAllZones()
{
    m_views->setCurrentIndex(0);
    resetFilters();
    m_sel.clear();
    refreshMap();
    m_map->flyTo(36.8000, 10.1800, 10);
    hint(QString("Toutes les zones sont affichées (%1). Sélectionnez un marqueur pour consulter ses détails.")
             .arg(m_store->all().size()));
}

void ZoneCard::exportCsv()
{
    const QString path = QFileDialog::getSaveFileName(this, "Exporter les zones", "zones_tunis.csv", "Fichier CSV compatible Excel (*.csv)");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        hint("Impossible d’écrire le fichier choisi.", true);
        return;
    }
    QString csv = QChar(0xFEFF);
    csv += "ID;Nom;Région / quartier;Superficie (km²);Population;Risque;Temps moyen (min);Interventions;Employés liés;Véhicules;Latitude;Longitude\n";
    auto cell = [](QString s) { s.replace('"', "\"\""); return QStringLiteral("\"") + s + QStringLiteral("\""); };
    for (const Zone &z : m_store->all()) {
        csv += QStringList({cell(z.id), cell(z.nom), cell(z.region), cell(QString::number(z.superficie, 'f', 2)),
                            cell(QString::number(z.population)), cell(z.risque), cell(QString::number(z.temps, 'f', 1)),
                            cell(QString::number(z.interventions)), cell(QString::number(z.employes)), cell(QString::number(z.vehicules)),
                            cell(QString::number(z.lat, 'f', 5)), cell(QString::number(z.lon, 'f', 5))}).join(';') + '\n';
    }
    file.write(csv.toUtf8());
    hint(QString("Export terminé : %1 zone(s) enregistrée(s) dans un fichier CSV ouvrable avec Excel.").arg(m_store->all().size()));
}

void ZoneCard::showStatistics()
{
    refreshStatistics();
    m_views->setCurrentIndex(1);
}

void ZoneCard::refreshStatistics()
{
    const QString previous = m_statsRegion->currentText();
    const bool filtered = m_statsRegion->currentIndex() > 0;
    const QSignalBlocker blocker(m_statsRegion);
    m_statsRegion->clear();
    m_statsRegion->addItem("Toutes les régions");
    for (int i = 1; i < m_region->count(); ++i)
        m_statsRegion->addItem(m_region->itemText(i));
    if (filtered) m_statsRegion->setCurrentIndex(qMax(0,m_statsRegion->findText(previous)));

    QList<Zone> zones;
    qint64 interventions = 0;
    double delay = 0;
    int alerts = 0;
    for (const Zone &z : m_store->all()) {
        if (m_statsRegion->currentIndex() && z.region != m_statsRegion->currentText()) continue;
        zones.append(z);
        interventions += z.interventions;
        delay += z.temps;
        if (z.sousCouverte(m_store->seuilActuel())) ++alerts;
    }
    const QLocale fr(QLocale::French);
    m_total->setText(fr.toString(interventions));
    m_delay->setText(zones.isEmpty() ? "—" : fr.toString(delay/zones.size(),'f',1)+" min");
    m_alertCount->setText(QString("%1 / %2").arg(alerts).arg(zones.size()));
    m_alertCaption->setText("Zones au-delà de "+fr.toString(m_store->seuilActuel(),'f',1)+" min");
    m_ring->setValues(zones,m_statsMetric->currentIndex()==1);
    while (auto *item = m_bars->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    std::sort(zones.begin(),zones.end(),[](const Zone &a,const Zone &b) {
        if (a.interventions != b.interventions) return a.interventions > b.interventions;
        return a.nom.localeAwareCompare(b.nom)<0;
    });
    if (!interventions)
        m_bars->addWidget(new QLabel(zones.isEmpty() ? "Aucune zone disponible." : "Aucune intervention renseignée pour ces zones."));
    for (const Zone &z : zones) {
        auto *bar = new InterventionBar(z,zones.first().interventions);
        connect(bar,&QPushButton::clicked,this,[this,id=z.id] { selectZone(id); });
        m_bars->addWidget(bar);
    }
    m_bars->addStretch();
}

void ZoneCard::refreshMap()
{
    QList<Zone> vis;
    for (const Zone &z : m_store->all()) {
        if (m_region->currentIndex() > 0 && z.region != m_region->currentText()) continue;
        if (m_niveau->currentIndex() > 0 && z.risque != m_niveau->currentText()) continue;
        vis.append(z);
    }
    m_map->setDraggable(m_mode == Move);
    m_map->setZones(vis, m_sel, m_store->seuilActuel());
}

void ZoneCard::selectZone(const QString &id, bool fly)
{
    m_views->setCurrentIndex(0);
    m_sel = id;
    emit zoneSelected(id);
    if (const Zone *z = m_store->find(id)) {
        if (m_form == Edit) fillForm(*z);
        if ((m_region->currentIndex() > 0 && m_region->currentText() != z->region) ||
            (m_niveau->currentIndex() > 0 && m_niveau->currentText() != z->risque))
            resetFilters();
        if (fly && z->geolocalisee) m_map->flyTo(z->lat, z->lon, 14);
        if (!z->geolocalisee) hint(z->id + " : coordonnées à renseigner.", true);
        refreshMap();
    }
}

bool ZoneCard::searchZone(const QString &text)
{
    const QString t = text.trimmed();
    if (t.isEmpty()) return false;
    for (const Zone &z : m_store->all())
        if (z.id.compare(t, Qt::CaseInsensitive) == 0 || z.nom.contains(t, Qt::CaseInsensitive) || z.region.contains(t, Qt::CaseInsensitive)) {
            resetFilters(); selectZone(z.id); return true;
        }
    hint("Aucune zone ne correspond à « " + t + " ».", true);
    return false;
}

void ZoneCard::setMode(Mode m)
{
    m_mode = m;
    m_bMove->setChecked(m == Move); m_bPlace->setChecked(m == Place);
    m_map->setCrosshair(m == Place);
    if (m == Move) hint("Mode déplacement : faites glisser le marqueur de la zone vers sa nouvelle position.");
    else if (m == Place) hint("Mode placement : cliquez sur la carte pour positionner la zone.");
    else hint("");
    refreshMap();
}

void ZoneCard::fillForm(const Zone &z)
{
    m_nom->setText(z.nom); m_fRegion->setCurrentText(z.region); m_fRisque->setCurrentText(z.risqueSaisi.isEmpty() ? z.risque : z.risqueSaisi); m_fSurface->setValue(z.superficie);
    m_fTemps->setValue(z.temps); m_fInterv->setValue(z.interventions); m_fEquipes->setValue(z.employes);
    m_fVeh->setValue(z.vehicules); m_fPop->setValue(z.population); m_fLat->setValue(z.lat); m_fLon->setValue(z.lon);
}

void ZoneCard::startAdd() { openForm(Add); }

void ZoneCard::openForm(Form f)
{
    m_views->setCurrentIndex(0);
    m_form = f;
    if (f == Add) {
        Zone z; z.id = m_store->nextId(); z.risque = "Moyen"; z.region = "Tunis"; z.temps = 10; z.equipes = 1; z.vehicules = m_store->oracleActif() ? 0 : 1;
        fillForm(z); m_nom->clear();
        m_formTitle->setText("Nouvelle zone " + z.id); m_pages->setCurrentIndex(0);
    } else if (f == Edit) {
        fillForm(*m_store->find(m_sel));
        m_formTitle->setText("Modifier " + m_sel); m_pages->setCurrentIndex(0);
    } else if (f == Delete) {
        const Zone *z = m_store->find(m_sel);
        m_confirmText->setText(QString("Voulez-vous vraiment supprimer %1 — %2 ?\nCette action est définitive.").arg(z->id, z->nom));
        m_pages->setCurrentIndex(1);
    }
    m_panel->show();
    if (f == Add) hint("Cliquez sur la carte pour choisir l'emplacement de la nouvelle zone.");
    else hint("");
    if (f == Add || f == Edit) m_map->setCrosshair(true);
}

void ZoneCard::closeForm()
{
    m_form = None; m_panel->hide(); m_map->setTemp(false); m_map->setCrosshair(m_mode == Place);
    if (m_mode == Idle) hint("");
}

void ZoneCard::saveForm()
{
    if (m_nom->text().trimmed().isEmpty()) { hint("Le nom de la zone est obligatoire.", true); return; }
    Zone z;
    if (m_form == Edit) {
        const Zone *current = m_store->find(m_sel);
        if (!current) {
            hint("La zone sélectionnée est introuvable.", true);
            return;
        }
        z = *current;
    } else {
        z.id = m_store->nextId();
    }
    z.nom = m_nom->text().trimmed(); z.region = m_fRegion->currentText().trimmed(); z.risque = m_fRisque->currentText(); z.risqueSaisi = z.risque; z.superficie = m_fSurface->value();
    z.temps = m_fTemps->value(); z.interventions = m_fInterv->value(); z.employes = m_fEquipes->value();
    z.vehicules = m_fVeh->value(); z.population = m_fPop->value(); z.lat = m_fLat->value(); z.lon = m_fLon->value(); z.geolocalisee = true;
    z.risqueHistorique = z.interventions > 0;
    if (z.risqueHistorique) z.risque = historicalRisk(z.interventions, z.temps, z.population, z.employes, m_store->seuilActuel());
    const bool add = (m_form == Add);
    if (!(add ? m_store->ajouter(z) : m_store->modifier(z))) return;
    if (add) { m_sel = z.id; resetFilters(); refreshMap(); }
    closeForm();
    hint(QString("Zone %1 %2.").arg(z.id, add ? "ajoutée" : "modifiée"));
    emit zoneSelected(z.id);
    m_map->flyTo(z.lat, z.lon, 14);
}

// ============================================================
//  ZonePrioCard
// ============================================================
enum ZoneOrder { RiskDescending, RiskAscending, TimeDescending, TimeAscending };

ZonePrioCard::ZonePrioCard(ZoneStore *store, QWidget *parent) : QFrame(parent), m_store(store)
{
    setObjectName("card");
    auto *v = new QVBoxLayout(this); v->setContentsMargins(14, 12, 14, 12);
    auto *h = new QHBoxLayout;
    auto *t = new QLabel("🔥  Zones à risque prioritaires"); t->setObjectName("cardTitle");
    m_sort = new QComboBox;
    m_sort->setAccessibleName("Tri des zones prioritaires");
    m_sort->addItem("Risque décroissant", RiskDescending);
    m_sort->addItem("Risque croissant", RiskAscending);
    m_sort->addItem("Temps décroissant", TimeDescending);
    m_sort->addItem("Temps croissant", TimeAscending);
    auto *all = new QPushButton("Voir tout ›"); all->setObjectName("link"); all->setCheckable(true);
    all->setCursor(Qt::PointingHandCursor);
    h->addWidget(t); h->addStretch(1); h->addWidget(m_sort); h->addWidget(all);
    v->addLayout(h);
    m_list = new QVBoxLayout; m_list->setSpacing(4); v->addLayout(m_list); v->addStretch(1);
    connect(all, &QPushButton::toggled, this, [this, all](bool expanded) {
        m_expanded = expanded;
        all->setText(expanded ? "Réduire" : "Voir tout ›");
        rebuild();
        if (expanded) emit voirTout();
    });
    connect(m_sort, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { rebuild(); });
    connect(m_store, &ZoneStore::changed, this, &ZonePrioCard::rebuild);
    rebuild();
}

void ZonePrioCard::rebuild()
{
    while (QLayoutItem *it = m_list->takeAt(0)) { delete it->widget(); delete it; }
    QList<Zone> zs = m_store->all();
    auto rank = [](const QString &r) { return r == "Élevé" ? 0 : r == "Moyen" ? 1 : 2; };
    const int order = m_sort->currentData().toInt();
    std::sort(zs.begin(), zs.end(), [&](const Zone &a, const Zone &b) {
        const int ra = rank(a.risque), rb = rank(b.risque);
        if (order == RiskAscending && ra != rb) return ra > rb;
        if (order == RiskDescending && ra != rb) return ra < rb;
        if (a.temps != b.temps)
            return order == TimeAscending ? a.temps < b.temps : a.temps > b.temps;
        if (ra != rb) return ra < rb;
        return a.id < b.id;
    });
    const auto limit = m_expanded ? zs.size() : qMin(qsizetype(4), zs.size());
    for (qsizetype i = 0; i < limit; ++i) {
        const Zone &z = zs[i];
        auto *row = new QPushButton; row->setObjectName("row"); row->setCursor(Qt::PointingHandCursor); row->setMinimumHeight(48);
        auto *h = new QHBoxLayout(row); h->setContentsMargins(6, 4, 6, 4);
        auto *ic = new QLabel(z.risque == "Faible" ? "✔" : z.risque == "Moyen" ? "⚠" : "🔥");
        ic->setFixedSize(34, 34); ic->setAlignment(Qt::AlignCenter);
        ic->setStyleSheet(QString("background:%1;border-radius:17px;color:%2;").arg(z.risque == "Moyen" ? "#fdf0d5" : "#fbe3e3", badgeColor(z.risque)));
        auto *tx = new QLabel(QString("<b>%1</b><br><span style='color:#777;font-size:11px'>%2 • %3 min%4</span>")
                                  .arg(z.nom, z.region, QString::number(z.temps, 'f', 1).replace('.', ','),
                                       z.sousCouverte(m_store->seuilActuel()) ? " ⚠" : ""));
        auto *b = new QLabel(z.risque); b->setAlignment(Qt::AlignCenter); b->setFixedSize(54, 30);
        b->setStyleSheet(QString("background:%1;color:white;border-radius:5px;font-weight:bold;").arg(badgeColor(z.risque)));
        for (QLabel *l : {ic, tx, b}) l->setAttribute(Qt::WA_TransparentForMouseEvents);
        h->addWidget(ic); h->addWidget(tx, 1); h->addWidget(b);
        connect(row, &QPushButton::clicked, this, [this, id = z.id] { emit zoneClicked(id); });
        m_list->addWidget(row);
    }
}



