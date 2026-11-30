QT += widgets printsupport sql charts multimedia

CONFIG += c++17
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
    modules/equipment/exports.cpp

HEADERS += \
    mainwindow.h \
    integ1/connexion.h \
    integ1/vehicule.h \
    modules/employee/employe.h \
    modules/employee/employee_mainwindow.h \
    modules/equipment/equipement.h \
    modules/equipment/equipementswindow.h \
    modules/equipment/exports.h

FORMS += \
    mainwindow.ui \
    modules/employee/employee_mainwindow.ui \
    modules/equipment/equipements.ui

RESOURCES += \
    resources.qrc \
    modules/employee/employee_resources.qrc \
    modules/equipment/resources_equipment.qrc
