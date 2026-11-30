QT += widgets printsupport sql charts multimedia

CONFIG += c++17
TARGET = Integration_Emp_Equip

SOURCES += \
    main.cpp \
    integration/integratedwindow.cpp \
    integration/emp_interv/gestioninterventions.cpp \
    integration/emp_interv/intervention.cpp \
    integration/emp_interv/affectation.cpp \
    integration/emp_interv/graphiques.cpp \
    employee_task_s11/connection.cpp \
    employee_task_s11/employe.cpp \
    employee_task_s11/mainwindow.cpp \
    equipement.cpp \
    equipementswindow.cpp \
    exports.cpp

HEADERS += \
    integration/integratedwindow.h \
    integration/emp_interv/gestioninterventions.h \
    integration/emp_interv/intervention.h \
    integration/emp_interv/affectation.h \
    integration/emp_interv/graphiques.h \
    employee_task_s11/connection.h \
    employee_task_s11/employe.h \
    employee_task_s11/mainwindow.h \
    equipement.h \
    equipementswindow.h \
    exports.h

FORMS += \
    integration/emp_interv/gestioninterventions.ui \
    employee_task_s11/mainwindow.ui \
    equipements.ui

RESOURCES += \
    resources.qrc \
    integration/emp_interv/emp_interv.qrc \
    resources_equipment.qrc \
    employee_task_s11/employee_resources.qrc
