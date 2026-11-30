QT += core gui widgets printsupport sql charts multimedia

CONFIG += c++17
TEMPLATE = app
TARGET = FireStationIntegrated
DESTDIR = $$OUT_PWD/bin
INCLUDEPATH += ../emna/Sources

SOURCES += \
    main.cpp \
    integration/integratedwindow.cpp \
    employee_task_s11/connection.cpp \
    employee_task_s11/employe.cpp \
    employee_task_s11/mainwindow.cpp \
    equipement.cpp \
    equipementswindow.cpp \
    exports.cpp \
    ../emna/Sources/gestioninterventions.cpp \
    ../emna/Sources/intervention.cpp \
    ../emna/Sources/affectation.cpp \
    ../emna/Sources/graphiques.cpp

HEADERS += \
    integration/integratedwindow.h \
    employee_task_s11/connection.h \
    employee_task_s11/employe.h \
    employee_task_s11/mainwindow.h \
    equipement.h \
    equipementswindow.h \
    exports.h \
    ../emna/Sources/gestioninterventions.h \
    ../emna/Sources/intervention.h \
    ../emna/Sources/affectation.h \
    ../emna/Sources/graphiques.h

FORMS += \
    employee_task_s11/mainwindow.ui \
    equipements.ui \
    ../emna/Sources/gestioninterventions.ui

RESOURCES += \
    resources.qrc \
    resources_equipment.qrc \
    employee_task_s11/employee_resources.qrc \
    ../emna/Sources/resources_interventions.qrc
