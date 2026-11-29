QT += widgets printsupport sql charts multimedia

CONFIG += c++17
TARGET = Integration_Emp_Equip

SOURCES += \
    main.cpp \
    integration/integratedwindow.cpp \
    employee_task_s11/connection.cpp \
    employee_task_s11/employe.cpp \
    employee_task_s11/mainwindow.cpp \
    equipement.cpp \
    equipementswindow.cpp \
    exports.cpp

HEADERS += \
    integration/integratedwindow.h \
    employee_task_s11/connection.h \
    employee_task_s11/employe.h \
    employee_task_s11/mainwindow.h \
    equipement.h \
    equipementswindow.h \
    exports.h

FORMS += \
    employee_task_s11/mainwindow.ui \
    equipements.ui

RESOURCES += \
    resources.qrc \
    resources_equipment.qrc \
    employee_task_s11/employee_resources.qrc
