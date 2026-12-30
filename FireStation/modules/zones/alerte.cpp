#include "alerte.h"
#include "zone.h"
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonArray>
#include <algorithm>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QTimer>
#include <QDateTime>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QUrl>
#include <QScrollArea>
#include <QStackedWidget>
#include <QFormLayout>
#include <QLineEdit>
#include <QRegularExpression>
#include <QNetworkRequest>

static QLabel *circle(const QString &txt, const QString &bg, const QString &fg)
{
    auto *l = new QLabel(txt); l->setFixedSize(34, 34); l->setAlignment(Qt::AlignCenter);
    l->setStyleSheet(QString("background:%1;color:%2;border-radius:17px;").arg(bg, fg));
    return l;
}

AlerteCard::AlerteCard(ZoneStore *store, QWidget *parent) : QFrame(parent), m_store(store)
{
    setObjectName("card");
    auto *v = new QVBoxLayout(this); v->setContentsMargins(14, 12, 14, 12);
    auto *h = new QHBoxLayout;
    auto *t = new QLabel("🔔  Alertes en temps réel"); t->setObjectName("cardTitle");

    h->addWidget(t); h->addStretch(1);
    v->addLayout(h);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setStyleSheet("QScrollArea { background: white; }");
    auto *content = new QWidget;
    content->setObjectName("alertContent");
    content->setStyleSheet("#alertContent { background: white; }");
    m_list = new QVBoxLayout(content);
    m_list->setContentsMargins(0, 0, 0, 0);
    m_list->setSpacing(6);
    m_list->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
    m_pages = new QStackedWidget;
    m_pages->addWidget(scroll);
    auto *editor = new QWidget;
    editor->setObjectName("smsEditor");
    editor->setStyleSheet(
        "#smsEditor { background: white; }"
        "#smsEditor QLabel { color: #202632; background: white; }"
        "#smsEditor QLineEdit { color: #17202b; background: white; border: 1px solid #758193;"
        " border-radius: 4px; padding: 5px; selection-background-color: #20558a; selection-color: white; }"
        "#smsEditor QPushButton { color: #202632; background: #f3f5f8; border: 1px solid #758193;"
        " border-radius: 4px; padding: 6px; }"
        "#smsEditor QPushButton#send { color: white; background: #a52529; border-color: #a52529; }");
    auto *layout = new QVBoxLayout(editor);
    m_preview = new QLabel;
    m_status = new QLabel;
    for (QLabel *label : {m_preview, m_status}) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
    }
    layout->addWidget(m_preview);
    m_lastSms = new QLabel;
    m_lastSms->setTextFormat(Qt::PlainText);
    m_lastSms->setWordWrap(true);
    m_refresh = new QPushButton("Actualiser le suivi");
    layout->addWidget(m_lastSms);
    layout->addWidget(m_refresh);
    connect(m_refresh, &QPushButton::clicked, this, [this] { refreshReceipt(m_zone); });
    auto *form = new QFormLayout;
    m_number = new QLineEdit(qEnvironmentVariable("TEXTBEE_RECIPIENT"));
    m_number->setPlaceholderText("22 345 678 ou +216…");
    m_key = new QLineEdit(qEnvironmentVariable("TEXTBEE_API_KEY"));
    m_key->setEchoMode(QLineEdit::Password);
    form->addRow("Destinataire", m_number);
    form->addRow("Clé API TextBee", m_key);
    layout->addLayout(form);
    layout->addWidget(m_status);
    auto *actions = new QHBoxLayout;
    m_back = new QPushButton("Retour");
    m_submit = new QPushButton("Vérifier le SMS");
    m_submit->setObjectName("send");
    actions->addWidget(m_back);
    actions->addWidget(m_submit);
    layout->addLayout(actions);
    layout->addStretch();
    auto *editorScroll = new QScrollArea;
    editorScroll->setFrameShape(QFrame::NoFrame);
    editorScroll->setWidgetResizable(true);
    editorScroll->setWidget(editor);
    m_pages->addWidget(editorScroll);
    v->addWidget(m_pages, 1);
    connect(m_number, &QLineEdit::textEdited, this, &AlerteCard::resetConfirmation);
    connect(m_key, &QLineEdit::textEdited, this, &AlerteCard::resetConfirmation);
    connect(m_back, &QPushButton::clicked, this, [this] { m_pages->setCurrentIndex(0); });
    connect(m_submit, &QPushButton::clicked, this, &AlerteCard::submitSms);
    m_smsNetwork = new QNetworkAccessManager(this);
    connect(m_store, &ZoneStore::changed, this, &AlerteCard::rebuild);
    rebuild();
}

void AlerteCard::rebuild()
{
    while (QLayoutItem *it = m_list->takeAt(0)) { delete it->widget(); delete it; }
    // alertes "sous-couverture" calculees depuis les zones (temps moyen > seuil)
    QList<Zone> zs = m_store->all();
    std::sort(zs.begin(), zs.end(), [](const Zone &a, const Zone &b) { return a.temps > b.temps; });

    for (const Zone &z : zs) {
        if (!z.sousCouverte(m_store->seuilActuel())) continue;

        auto *row = new QWidget; auto *h = new QHBoxLayout(row); h->setContentsMargins(0, 0, 0, 0);
        auto *tx = new QLabel(QString("<b>Zone sous-couverte — %1</b><br><span style='color:#777;font-size:11px'>Temps moyen %2 min (seuil %3 min)</span>")
                                  .arg(z.nom.toHtmlEscaped(), QString::number(z.temps, 'f', 1).replace('.', ','),
                                       QString::number(m_store->seuilActuel(), 'f', 1).replace('.', ',')));
        tx->setWordWrap(true);
        auto *b = new QPushButton("Alerte"); b->setObjectName("alert"); b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, [this, id = z.id] { emit zoneClicked(id); });
        auto *sms = new QPushButton("SMS"); sms->setObjectName("tool"); sms->setCursor(Qt::PointingHandCursor);
        const QString message = QString("Alerte Fire Station : %1 est sous-couverte. Délai moyen %2 min, seuil %3 min.")
                                    .arg(z.nom, QString::number(z.temps, 'f', 1), QString::number(m_store->seuilActuel(), 'f', 1));
        sms->setEnabled(!m_smsPending);
        connect(sms, &QPushButton::clicked, this, [this, id = z.id, message] { openSms(id, message); });
        h->addWidget(circle("⏱", "#fbe3e3", "#d32f2f")); h->addWidget(tx, 1); h->addWidget(sms); h->addWidget(b);
        m_list->addWidget(row);
        if (m_receipts.contains(z.id)) {
            auto *receipt = new QLabel(m_receipts.value(z.id).label);
            receipt->setTextFormat(Qt::PlainText);
            receipt->setWordWrap(true);
            m_list->addWidget(receipt);
        }
    }
    if (m_list->count() == 0) m_list->addWidget(new QLabel("Aucune zone sous-couverte."));
}

void AlerteCard::resetConfirmation()
{
    m_confirming = false;
    m_submit->setText("Vérifier le SMS");
    m_status->clear();
}

void AlerteCard::openSms(const QString &zone, const QString &message)
{
    if (m_smsPending) return;
    resetConfirmation();
    m_submit->setEnabled(true);
    m_number->setReadOnly(false);
    m_key->setReadOnly(false);
    m_zone = zone;
    displayReceipt();
    m_preview->setText(message);
    m_pages->setCurrentIndex(1);
    m_number->setFocus();
}

void AlerteCard::submitSms()
{
    if (m_smsPending) return;
    QString recipient = m_number->text().trimmed();
    recipient.remove(QRegularExpression(QStringLiteral("[\\s().-]"), QRegularExpression::UseUnicodePropertiesOption));
    for (QChar &digit : recipient) {
        if (digit.isDigit()) digit = QChar('0' + digit.digitValue());
    }
    if (recipient.startsWith("00")) recipient.replace(0, 2, "+");
    else if (QRegularExpression("^[0-9]{8}$").match(recipient).hasMatch()) recipient.prepend("+216");
    else if (QRegularExpression("^216[0-9]{8}$").match(recipient).hasMatch()) recipient.prepend("+");
    static const QRegularExpression international("^\\+[1-9][0-9]{7,14}$");
    if (!international.match(recipient).hasMatch()) {
        m_status->setText("Saisissez un numéro tunisien à 8 chiffres ou un numéro international.");
        m_number->setFocus();
        return;
    }
    const QString key = m_key->text().trimmed();
    if (key.isEmpty()) {
        m_status->setText("Saisissez votre clé API TextBee.");
        m_key->setFocus();
        return;
    }
    if (!m_confirming) {
        m_number->setText(recipient);
        m_status->setText("Destinataire confirmé pour cet envoi : " + recipient);
        m_submit->setText("Confirmer et envoyer");
        m_confirming = true;
        return;
    }
    const QString message = m_preview->text();
    QNetworkRequest request(QUrl("https://api.textbee.dev/api/v1/gateway/send-sms"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("x-api-key", key.toUtf8());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    QJsonObject payload{{"recipients", QJsonArray{recipient}}, {"message", message}};
    const QString device = qEnvironmentVariable("TEXTBEE_DEVICE_ID").trimmed();
    if (!device.isEmpty()) payload.insert("deviceId", device);

    m_smsPending = true;
    m_submit->setEnabled(false);
    m_number->setReadOnly(true);
    m_key->setReadOnly(true);
    m_back->setEnabled(false);
    m_status->setText("Envoi en cours…");
    rebuild();
    auto *reply = m_smsNetwork->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, zone = m_zone] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto response = QJsonDocument::fromJson(reply->readAll()).object();
        const auto batch = response.value("data").toObject().value("smsBatchId").toString();
        const bool accepted = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
        reply->deleteLater();
        m_smsPending = false;
        m_back->setEnabled(true);
        rebuild();
        if (accepted) {
            Receipt receipt;
            receipt.key = key;
            receipt.batch = batch;
            receipt.label = "Dernier SMS : accepté à " + QTime::currentTime().toString("HH:mm:ss");
            if (batch.isEmpty()) receipt.label += " · suivi indisponible";
            m_receipts.insert(zone, receipt);
            m_status->clear();
            displayReceipt();
            rebuild();
            if (!batch.isEmpty()) refreshReceipt(zone);
        } else {
            resetConfirmation();
            m_submit->setEnabled(true);
            m_number->setReadOnly(false);
            m_key->setReadOnly(false);
            if (status == 401 || status == 403) m_key->clear();
            QString detail = status ? QString("Code HTTP %1.").arg(status)
                                          : QString("Aucune réponse reçue. Vérifiez le tableau de bord avant de réessayer.");
            QString reason = response.value("message").toString();
            for (const auto &item : response.value("message").toArray())
                if (item.isString()) reason += item.toString() + "\n";
            const QString error = response.value("error").toString();
            if (!error.isEmpty() && error != reason) reason += "\n" + error;
            if (!reason.trimmed().isEmpty()) detail += "\n" + reason.trimmed().left(600);
            if (reason.contains("device", Qt::CaseInsensitive))
                detail += "\nVérifiez que votre téléphone Android est enregistré et activé dans TextBee.";
            m_status->setText(detail);
        }
    });
}

void AlerteCard::displayReceipt()
{
    const auto receipt = m_receipts.value(m_zone);
    m_lastSms->setText(receipt.label);
    m_lastSms->setVisible(!receipt.label.isEmpty());
    m_refresh->setVisible(!receipt.batch.isEmpty());
    m_refresh->setEnabled(!receipt.pending);
}

void AlerteCard::refreshReceipt(const QString &zone)
{
    if (!m_receipts.contains(zone)) return;
    auto &receipt = m_receipts[zone];
    if (receipt.batch.isEmpty() || receipt.pending) return;
    QUrl url("https://api.textbee.dev/api/v1/gateway/messages");
    QUrlQuery query;
    query.addQueryItem("smsBatchId", receipt.batch);
    query.addQueryItem("direction", "sent");
    query.addQueryItem("limit", "1");
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("x-api-key", receipt.key.toUtf8());
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    receipt.pending = true;
    displayReceipt();
    auto *reply = m_smsNetwork->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, zone, batch = receipt.batch] {
        reply->deleteLater();
        auto &r = m_receipts[zone];
        if (r.batch != batch) return;
        r.pending = false;
        const auto rows = QJsonDocument::fromJson(reply->readAll()).object()["data"].toArray();
        const auto row = rows.isEmpty() ? QJsonObject() : rows.first().toObject();
        const QString status = row["status"].toString();
        static const QHash<QString, QString> states{
            {"pending","en attente"}, {"dispatched","transmis au téléphone"}, {"sent","envoyé"},
            {"delivered","livré"}, {"failed","échec"}, {"unknown","état inconnu"}
        };
        bool available = reply->error() == QNetworkReply::NoError && row["smsBatch"].toString() == batch;
        if (available) {
            auto at = QDateTime::fromString(row["updatedAt"].toString(), Qt::ISODate);
            r.label = "Dernier SMS : " + states.value(status, "état inconnu");
            if (at.isValid()) r.label += " · " + at.toLocalTime().toString("dd/MM HH:mm:ss");
        }
        if (m_zone == zone) {
            displayReceipt();
            if (!available) m_lastSms->setText(r.label + "\nActualisation indisponible pour le moment.");
        }
        rebuild();
    });
}
// ---------------- Meteo (Open-Meteo, gratuit, sans cle) ----------------
MeteoCard::MeteoCard(QWidget *parent) : QFrame(parent), m_net(new QNetworkAccessManager(this))
{
    setObjectName("meteo");
    auto *v = new QVBoxLayout(this); v->setContentsMargins(16, 12, 16, 12);
    auto *city = new QLabel("Tunis"); city->setStyleSheet("color:white;font-size:16px;font-weight:bold;");
    m_temp = new QLabel("—"); m_temp->setStyleSheet("color:white;font-size:34px;font-weight:bold;");
    m_desc = new QLabel("Météo indisponible"); m_desc->setStyleSheet("color:#e8f1ff;");
    v->addWidget(city); v->addWidget(m_temp); v->addWidget(m_desc); v->addStretch(1);
    charger();
    auto *tm = new QTimer(this); connect(tm, &QTimer::timeout, this, &MeteoCard::charger); tm->start(15 * 60 * 1000);
}

void MeteoCard::charger()
{
    QNetworkReply *r = m_net->get(QNetworkRequest(QUrl(
        "https://api.open-meteo.com/v1/forecast?latitude=36.8&longitude=10.18&current=temperature_2m,weather_code,wind_speed_10m")));
    connect(r, &QNetworkReply::finished, this, [this, r] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) { m_temp->setText("—"); m_desc->setText("Météo indisponible"); return; }
        const QJsonObject c = QJsonDocument::fromJson(r->readAll()).object()["current"].toObject();
        const int code = c["weather_code"].toInt();
        QString d = code == 0 ? "☀ Ciel dégagé" : code < 4 ? "⛅ Nuageux" : code < 50 ? "🌫 Brouillard" : code < 70 ? "🌧 Pluie"
                  : code < 80 ? "❄ Neige" : code < 90 ? "🌦 Averses" : "⛈ Orage";
        m_temp->setText(QString::number(c["temperature_2m"].toDouble(), 'f', 0) + " °C");
        m_desc->setText(QString("%1 · vent %2 km/h").arg(d).arg(c["wind_speed_10m"].toDouble(), 0, 'f', 0));
    });
}




