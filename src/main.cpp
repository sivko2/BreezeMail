#include "AppInfo.h"
#include "ContactStore.h"
#include "HelpDocument.h"
#include "ImageStore.h"
#include "MailEngine.h"
#include "MailLabeler.h"
#include "MailWriter.h"
#include "MessageView.h"
#include "ModelStore.h"
#include "Scanner.h"
#include "Settings.h"
#include "SingleInstance.h"
#include "Translator.h"
#include "TrayController.h"

#ifdef BREEZE_TEST
#include "TestDriver.h"
#endif

#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>

// QML module that holds the C++ objects
static const char *const CORE_URI = "BreezeMail.Core";

/*
 * Starts BreezeMail: single instance check, mail engine, then the QML user interface
 * (intro, tray, main window and dialogs).
 *
 * Parameters:
 * - argc: Number of command line arguments.
 * - argv_ptr_ptr: Command line arguments.
 *
 * Returns: Process exit code.
 */
int main(int argc, char **argv_ptr_ptr)
{
    // Compiled QML on disk would tell which program ran; everything is built in anyway
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    // Neither compiled shaders are written to the user's profile
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);

    QApplication app(argc, argv_ptr_ptr);
    QApplication::setApplicationName(QStringLiteral("BreezeMail"));
    QApplication::setOrganizationName(QStringLiteral("BreezeMail"));
    QApplication::setQuitOnLastWindowClosed(false);
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/BreezeMail/resources/icons/breezemail.svg")));

    // A mailto: address on the command line opens a new message
    const QStringList arguments = QApplication::arguments();
    const QString argument = arguments.size() > 1 ? arguments.at(1) : QString();
    // Started by Windows at login: the main window stays closed
    const bool trayOnly = argument == QLatin1String(TRAY_SWITCH);
    const QString address = trayOnly ? QString() : argument;
    SingleInstance instance;

    if (!instance.claim(address, trayOnly))
    {
        return 0;
    }

    // "--quit" only closes a running BreezeMail; with none running there is nothing to do
    if (address == QLatin1String("--quit"))
    {
        return 0;
    }

    QQuickStyle::setStyle(QStringLiteral("Material"));

#ifdef BREEZE_TEST
    TestDriver::prepare();
#endif

    AppInfo info;
    Settings settings;
    // Created first: everything else that follows a new language then finds its texts
    Translator translator(&settings);
    settings.repairStartAtLogin();
    ContactStore contacts(&settings);
    MailEngine mail(&settings, &contacts);
    ModelStore models(&settings, mail.resolver());
    MailLabeler labeler(&mail, &models);
    MailWriter writer(&mail, &models, labeler.local());
    Scanner scanner(&mail);
    TrayController tray;
    HelpDocument help;

    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "AppInfo", &info);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Settings", &settings);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Contacts", &contacts);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Mail", &mail);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Scanner", &scanner);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Labeler", &labeler);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Writer", &writer);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "LocalModels", &models);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Help", &help);
    qmlRegisterSingletonInstance(CORE_URI, 1, 0, "Tray", &tray);
    qmlRegisterType<MessageView>(CORE_URI, 1, 0, "MessageView");
    qmlRegisterUncreatableType<MessageListModel>(CORE_URI, 1, 0, "MessageListModel", QStringLiteral("Created by Mail"));

    QObject::connect(&instance, &SingleInstance::activateRequested, &tray, &TrayController::openRequested);
    QObject::connect(&instance, &SingleInstance::quitRequested, &app, &QCoreApplication::quit, Qt::QueuedConnection);

    // Views are destroyed before the mail engine they use
    QQmlApplicationEngine *qml_ptr = new QQmlApplicationEngine;
    NoNetworkFactory noNetwork;
    qml_ptr->setNetworkAccessManagerFactory(&noNetwork);
    qml_ptr->addImageProvider(QStringLiteral("mail"), new MailImageProvider(mail.images()));
    qml_ptr->setInitialProperties({ { QStringLiteral("startAddress"), address }, { QStringLiteral("trayOnly"), trayOnly } });

    QObject::connect(qml_ptr, &QQmlApplicationEngine::objectCreationFailed, &app, []()
    {
        QCoreApplication::exit(-1);
    }, Qt::QueuedConnection);
    QObject::connect(&instance, &SingleInstance::openRequested, qml_ptr, [qml_ptr](const QString &link)
    {
        if (!qml_ptr->rootObjects().isEmpty())
        {
            QMetaObject::invokeMethod(qml_ptr->rootObjects().constFirst(), "openMailto", Q_ARG(QVariant, link));
        }
    });
    QObject::connect(&settings, &Settings::languageChanged, &info, &AppInfo::textsChanged);
    QObject::connect(&settings, &Settings::languageChanged, &tray, &TrayController::retranslate);
    QObject::connect(&settings, &Settings::languageChanged, &models, &ModelStore::namesChanged);
    QObject::connect(&settings, &Settings::languageChanged, qml_ptr, &QQmlEngine::retranslate);
    qml_ptr->loadFromModule("BreezeMail", "Main");

#ifdef BREEZE_TEST
    TestDriver driver(qml_ptr, &mail);
#endif

    const int result = QApplication::exec();
    mail.burn();
    delete qml_ptr;

    return result;
}
