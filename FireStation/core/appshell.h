#ifndef APPSHELL_H
#define APPSHELL_H

// ===========================================================================
//  AppShell : fenetre principale de l'application integree Fire Station
//   - barre laterale UNIQUE (meme style que le module Zones) pour tous les modules
//   - page « Menu principal » avec les modules autorises selon le role connecte
//   - bouton « Reconnexion » : retour a la fenetre de connexion (Face ID / login)
//   Droits d'acces (Session::can) :
//     CHEF    : tous les modules
//     RH      : Employes, Vehicules, Equipements
//     EMPLOYE : Interventions, Zones de couverture, Campagnes, Equipements
// ===========================================================================

#include <QFrame>
#include <QMainWindow>
#include <QMap>
#include <QPixmap>

class QButtonGroup;
class QLabel;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

// Code de sortie de la boucle Qt utilise par main.cpp pour relancer la connexion
constexpr int kCodeReconnexion = 1001;

// Panneau lateral : image du pompier calee en bas + degrade (repris du module Zones)
class SharedSideBar : public QFrame
{
public:
    explicit SharedSideBar(QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QPixmap m_bg;
};

class AppShell : public QMainWindow
{
    Q_OBJECT
public:
    // Identifiants des modules integres
    enum Page { Menu = 0, Interventions, Employes, Vehicules, Equipements, Zones, Campagnes };

    explicit AppShell(const QString &infoBase, QWidget *parent = nullptr);

    void ouvrir(int page);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    struct Module {
        int page;
        QString icone, titre, description;
        bool autorise;
    };

    QFrame *construireSidebar();
    QWidget *construireMenu();
    QWidget *creerModule(int page);
    void integrer(QWidget *fenetre);
    void reconnexion();

    QList<Module> m_modules;
    QString m_infoBase;
    QStackedWidget *m_pages = nullptr;
    QButtonGroup *m_nav = nullptr;
    QMap<int, QWidget *> m_crees;         // modules deja construits (creation a la demande)
    bool m_sortieVolontaire = false;
};

#endif // APPSHELL_H
