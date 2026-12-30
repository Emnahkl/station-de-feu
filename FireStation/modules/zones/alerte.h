#pragma once
// alerte.h : alertes en temps reel + meteo (cartes de la colonne de droite)
#include <QFrame>
#include <QLabel>
#include <QHash>
class QNetworkAccessManager;
class QVBoxLayout;
class ZoneStore;
class QLineEdit;
class QPushButton;
class QStackedWidget;

class AlerteCard : public QFrame {
    Q_OBJECT
public:
    AlerteCard(ZoneStore *store, QWidget *parent = nullptr);
signals:
    void zoneClicked(const QString &id);
private:
    void rebuild();
    void openSms(const QString &zone, const QString &message);
    struct Receipt {
        QString batch, key, label;
        bool pending = false;
    };
    QHash<QString, Receipt> m_receipts;
    QString m_zone;
    QLabel *m_lastSms;
    QPushButton *m_refresh;
    void displayReceipt();
    void refreshReceipt(const QString &zone);
    void submitSms();
    void resetConfirmation();
    QStackedWidget *m_pages;
    QLineEdit *m_number, *m_key;
    QLabel *m_preview, *m_status;
    QPushButton *m_submit, *m_back;
    bool m_confirming = false;
    QNetworkAccessManager *m_smsNetwork;

    bool m_smsPending = false;
    ZoneStore *m_store;
    QVBoxLayout *m_list;
};

class MeteoCard : public QFrame {
    Q_OBJECT
public:
    explicit MeteoCard(QWidget *parent = nullptr);
private:
    void charger();
    QNetworkAccessManager *m_net;
    QLabel *m_temp, *m_desc;
};


