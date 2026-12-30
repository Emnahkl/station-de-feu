# ===========================================================================
#  Fire Station — application integree (6 modules, base Oracle commune)
#  Ouvrir ce fichier dans Qt Creator (kit Qt 6 MinGW 64 bits ou Qt 5.15)
# ===========================================================================
QT += core gui widgets sql network charts multimedia printsupport serialport

CONFIG += c++17
TARGET = FireStation
TEMPLATE = app
msvc: QMAKE_CXXFLAGS += /utf-8

INCLUDEPATH += core \
               modules/employes modules/equipements modules/vehicules \
               modules/interventions modules/zones modules/campagnes

SOURCES += \
    main.cpp \
    core/connection.cpp \
    core/appshell.cpp \
    modules/employes/employe.cpp \
    modules/employes/employeemainwindow.cpp \
    modules/equipements/equipement.cpp \
    modules/equipements/equipementswindow.cpp \
    modules/equipements/exports.cpp \
    modules/vehicules/vehicule.cpp \
    modules/vehicules/vehiclewindow.cpp \
    modules/interventions/gestioninterventions.cpp \
    modules/interventions/intervention.cpp \
    modules/interventions/affectation.cpp \
    modules/interventions/graphiques.cpp \
    modules/interventions/capteurflamme.cpp \
    modules/interventions/arduinobarriere.cpp \
    modules/interventions/departcamion.cpp \
    modules/employes/lecteurrfid.cpp \
    core/portsarduino.cpp \
    modules/zones/zone.cpp \
    modules/zones/alerte.cpp \
    modules/zones/equipe.cpp \
    modules/zones/zonemainwindow.cpp \
    modules/campagnes/campagne.cpp \
    modules/campagnes/campagnedb.cpp \
    modules/campagnes/campagnemetiers.cpp \
    modules/campagnes/campagneswindow.cpp \
    modules/campagnes/gifwriter.cpp \
    modules/campagnes/menulateral.cpp

HEADERS += \
    core/connection.h \
    core/appshell.h \
    modules/employes/employe.h \
    modules/employes/employeemainwindow.h \
    modules/equipements/equipement.h \
    modules/equipements/equipementswindow.h \
    modules/equipements/exports.h \
    modules/vehicules/vehicule.h \
    modules/vehicules/vehiclewindow.h \
    modules/interventions/gestioninterventions.h \
    modules/interventions/intervention.h \
    modules/interventions/affectation.h \
    modules/interventions/graphiques.h \
    modules/interventions/capteurflamme.h \
    modules/interventions/arduinobarriere.h \
    modules/interventions/departcamion.h \
    modules/employes/lecteurrfid.h \
    core/portsarduino.h \
    modules/zones/zone.h \
    modules/zones/alerte.h \
    modules/zones/equipe.h \
    modules/zones/zonemainwindow.h \
    modules/campagnes/campagne.h \
    modules/campagnes/campagnedb.h \
    modules/campagnes/campagnemetiers.h \
    modules/campagnes/campagneswindow.h \
    modules/campagnes/gifwriter.h \
    modules/campagnes/menulateral.h

FORMS += \
    modules/employes/employeemainwindow.ui \
    modules/equipements/equipements.ui \
    modules/vehicules/vehiclewindow.ui \
    modules/interventions/gestioninterventions.ui

RESOURCES += \
    resources/common.qrc \
    modules/employes/employee_resources.qrc \
    modules/equipements/resources_equipment.qrc \
    modules/zones/zones.qrc \
    modules/campagnes/campagnes.qrc
