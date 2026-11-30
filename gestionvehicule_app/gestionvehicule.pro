QT += widgets printsupport sql charts multimedia

CONFIG += c++17
INCLUDEPATH += modules/campaign
TARGET = gestionvehicule

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    integ1/connexion.cpp \
    integ1/vehicule.cpp \
    modules/employee/employe.cpp \
    modules/employee/employee_mainwindow.cpp \
    modules/equipment/equipement.cpp \
    modules/equipment/equipementswindow.cpp \
    modules/equipment/exports.cpp \
    modules/campaign/campagne.cpp \
    modules/campaign/campagneswindow.cpp \
    modules/campaign/campagnemetiers.cpp \
    modules/campaign/campagnedb.cpp \
    modules/campaign/gifwriter.cpp \
    modules/campaign/menulateral.cpp

HEADERS += \
    mainwindow.h \
    integ1/connexion.h \
    integ1/vehicule.h \
    modules/employee/employe.h \
    modules/employee/employee_mainwindow.h \
    modules/equipment/equipement.h \
    modules/equipment/equipementswindow.h \
    modules/equipment/exports.h \
    modules/campaign/campagne.h \
    modules/campaign/campagneswindow.h \
    modules/campaign/campagnemetiers.h \
    modules/campaign/campagnedb.h \
    modules/campaign/gifwriter.h \
    modules/campaign/menulateral.h

FORMS += \
    mainwindow.ui \
    modules/employee/employee_mainwindow.ui \
    modules/equipment/equipements.ui

RESOURCES += \
    resources.qrc \
    modules/employee/employee_resources.qrc \
    modules/equipment/resources_equipment.qrc
