#include "TestDriver.h"

#include "AccountStore.h"
#include "HelpDocument.h"
#include "LabelPrompt.h"
#include "MailEngine.h"
#include "MailLabeler.h"
#include "MailWriter.h"
#include "MessageView.h"
#include "ModelStore.h"
#include "Translator.h"
#include "TrayController.h"
#include "ScannerDevice.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSslConfiguration>
#include <QTextStream>
#include <QThread>
#include <QTest>
#include <QTimer>
#include <QUrlQuery>

// Time between two steps, in milliseconds
static const int STEP_MS = 1300;

/*
 * Finds an item below another one by the value of a property.
 *
 * Parameters:
 * - item_ptr: Where to start.
 * - name_ptr: Property.
 * - value: Wanted value.
 *
 * Returns: Item or null.
 */
static QQuickItem *findItem(QQuickItem *item_ptr, const char *name_ptr, const QVariant &value)
{
    if (item_ptr->property(name_ptr) == value && item_ptr->isVisible())
    {
        return item_ptr;
    }

    const QList<QQuickItem *> children = item_ptr->childItems();

    for (QQuickItem *child_ptr : children)
    {
        QQuickItem *found_ptr = findItem(child_ptr, name_ptr, value);

        if (found_ptr != nullptr)
        {
            return found_ptr;
        }
    }

    return nullptr;
}

void TestDriver::prepare()
{
    QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest"), QSettings::NativeFormat).clear();
    // The steps look for English texts, whatever language Windows speaks
    QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest\\BreezeMail"), QSettings::NativeFormat)
        .setValue(QStringLiteral("Language"), QStringLiteral("en"));
    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.addCaCertificates(qEnvironmentVariable("BREEZE_TEST_CA"));
    QSslConfiguration::setDefaultConfiguration(ssl);
}

TestDriver::TestDriver(QQmlApplicationEngine *qml_ptr, MailEngine *mail_ptr)
    : m_qml_ptr(qml_ptr)
    , m_mail_ptr(mail_ptr)
    , m_count(0)
    , m_step(0)
    , m_failures(0)
{
    connect(mail_ptr, &MailEngine::sendFinished, this, [this](const QString &, bool ok, const QString &error)
    {
        m_sent.append(ok ? QStringLiteral("ok") : error);
    });
    connect(mail_ptr, &MailEngine::passwordRequested, this, [this](const QString &, const QString &, const QString &error)
    {
        m_passwords.append(error);
    });
    connect(mail_ptr, &MailEngine::notice, this, [](const QString &text)
    {
        QTextStream(stdout) << "notice: " << text << Qt::endl;
    });
    QTimer::singleShot(700, this, [this]()
    {
        shot(QStringLiteral("00-intro"), QStringLiteral("BreezeMail - Private Email Client"));
    });
    QTimer::singleShot(3200, this, &TestDriver::next);
}

void TestDriver::checkProvidersAndStart()
{
    const auto imap = [this](const QString &email, const QString &provider)
    {
        return m_mail_ptr->suggestServers(email, provider).value(QStringLiteral("imapHost")).toString();
    };
    check(m_mail_ptr->mailProviders().size() == 5, QStringLiteral("five providers are offered"));
    check(imap(QStringLiteral("a@GMAIL.com"), QString()) == QLatin1String("imap.gmail.com")
              && imap(QString(), QStringLiteral("qq")) == QLatin1String("imap.qq.com")
              && imap(QStringLiteral("a@yahoo.co.uk"), QString()) == QLatin1String("imap.mail.yahoo.com")
              && imap(QStringLiteral("a@hotmail.fr"), QString()) == QLatin1String("outlook.office365.com"),
          QStringLiteral("providers are found by address and by choice"));
    check(imap(QStringLiteral("a@firm.example"), QStringLiteral("gmail")) == QLatin1String("imap.gmail.com")
              && imap(QStringLiteral("a@me.com"), QStringLiteral("gmail")) == QLatin1String("imap.mail.me.com"),
          QStringLiteral("own domain keeps the choice, a known address wins"));
    check(imap(QStringLiteral("a@live.example.com"), QString()) == QLatin1String("imap.live.example.com")
              && imap(QStringLiteral("a@yahoo.co.jp"), QString()) == QLatin1String("imap.yahoo.co.jp"),
          QStringLiteral("similar domains are not mistaken"));
    const QVariantMap outlook = m_mail_ptr->suggestServers(QStringLiteral("a@outlook.com"));
    check(outlook.value(QStringLiteral("webSignIn")).toBool() && !outlook.value(QStringLiteral("unsupported")).toBool(),
          QStringLiteral("Outlook.com uses the browser"));
    check(AccountStore::cleanPassword(QStringLiteral("imap.gmail.com"), QStringLiteral("abcd efgh\u00a0ijkl mnop ")) == QLatin1String("abcdefghijklmnop")
              && AccountStore::cleanPassword(QStringLiteral("imap.gmx.net"), QStringLiteral("a b ")) == QLatin1String("a b "),
          QStringLiteral("spaces are removed from app passwords only"));

    Settings *settings_ptr = m_mail_ptr->settings();
    QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest\\Run"), QSettings::NativeFormat);
    QSettings approved(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest\\StartupApproved"), QSettings::NativeFormat);
    check(!settings_ptr->startAtLogin(), QStringLiteral("start at login is off by default"));
    settings_ptr->setStartAtLogin(true);
    run.sync();
    check(settings_ptr->startAtLogin() && run.value(QStringLiteral("BreezeMail")).toString().endsWith(QLatin1String("BreezeMail.exe\" --tray")),
          QStringLiteral("start at login: ") + run.value(QStringLiteral("BreezeMail")).toString());
    approved.setValue(QStringLiteral("BreezeMail"), QByteArray::fromHex("030000000000000000000000"));
    approved.sync();
    check(!settings_ptr->startAtLogin(), QStringLiteral("turned off in the Task Manager is seen"));
    settings_ptr->setStartAtLogin(true);
    check(settings_ptr->startAtLogin(), QStringLiteral("and can be turned on again"));
    run.setValue(QStringLiteral("BreezeMail"), QStringLiteral("\"C:\\gone\\BreezeMail.exe\" --tray"));
    run.sync();
    settings_ptr->repairStartAtLogin();
    run.sync();
    check(!run.value(QStringLiteral("BreezeMail")).toString().contains(QStringLiteral("gone")), QStringLiteral("entry of a moved program is repaired"));
    settings_ptr->setStartAtLogin(false);
    run.sync();
    check(!settings_ptr->startAtLogin() && !run.contains(QStringLiteral("BreezeMail")), QStringLiteral("start at login is turned off"));
}

void TestDriver::browse(const QUrl &url)
{
    const QUrlQuery query(url);
    const auto field = [&query](const char *name_ptr)
    {
        return query.queryItemValue(QString::fromLatin1(name_ptr), QUrl::FullyDecoded);
    };
    const QString redirect = field("redirect_uri");
    check(url.path() == QLatin1String("/common/oauth2/v2.0/authorize") && field("client_id") == QLatin1String("test-client")
              && field("scope").contains(QLatin1String("https://outlook.office.com/IMAP.AccessAsUser.All ")) && field("login_hint") == QLatin1String("test@web.test")
              && field("code_challenge").size() == 43 && field("code_challenge_method") == QLatin1String("S256") && redirect.startsWith(QLatin1String("http://localhost:")),
          QStringLiteral("browser is opened for the sign-in"));

    QNetworkAccessManager *network_ptr = new QNetworkAccessManager(this);
    network_ptr->setProxy(QNetworkProxy::NoProxy);
    // First somebody who does not know the secret state, then the real answer
    const QStringList answers = { QStringLiteral("/?code=evil&state=wrong"), QStringLiteral("/favicon.ico"),
                                  QStringLiteral("/?code=%1&state=%2").arg(field("code_challenge"), field("state")) };

    for (int i = 0; i < answers.size(); ++i)
    {
        QTimer::singleShot(i * 150, this, [this, network_ptr, address = QUrl(redirect + answers.at(i))]()
        {
            QNetworkReply *reply_ptr = network_ptr->get(QNetworkRequest(address));
            connect(reply_ptr, &QNetworkReply::finished, this, [this, reply_ptr]()
            {
                m_pages.append(reply_ptr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toString());
                reply_ptr->deleteLater();
            });
        });
    }
}

bool TestDriver::toastVisible() const
{
    for (const QWindow *window_ptr : QGuiApplication::allWindows())
    {
        if (window_ptr->title() == QLatin1String("New mail") && window_ptr->isVisible())
        {
            return true;
        }
    }

    return false;
}

void TestDriver::checkOnline()
{
    DohResolver *resolver_ptr = new DohResolver(this);
    resolver_ptr->setEndpoint(m_mail_ptr->settings()->dohUrl());
    MailConnection *good_ptr = new MailConnection(m_mail_ptr->settings(), resolver_ptr, this);
    connect(good_ptr, &MailConnection::received, this, [this, good_ptr]()
    {
        check(good_ptr->isEncrypted() && good_ptr->receive().startsWith("* OK"), QStringLiteral("online: greeting of a real mail server"));
        QTextStream(stdout) << good_ptr->securityInfo().value(QStringLiteral("protocol")).toString() << Qt::endl;
        good_ptr->close();
    });
    connect(good_ptr, &MailConnection::failed, this, [this](const QString &error)
    {
        check(false, QStringLiteral("online: real mail server: ") + error);
    });
    good_ptr->open(QStringLiteral("imap.gmail.com"), 993, false);

    for (const QString &host : { QStringLiteral("expired.badssl.com"), QStringLiteral("wrong.host.badssl.com"), QStringLiteral("self-signed.badssl.com") })
    {
        MailConnection *bad_ptr = new MailConnection(m_mail_ptr->settings(), resolver_ptr, this);
        connect(bad_ptr, &MailConnection::ready, this, [this, host]()
        {
            check(false, QStringLiteral("online: bad certificate was accepted: ") + host);
        });
        connect(bad_ptr, &MailConnection::failed, this, [this, host](const QString &error)
        {
            check(error.contains(QStringLiteral("certificate")), QStringLiteral("online: ") + error);
        });
        bad_ptr->open(host, 443, false);
    }

    ImageLoader *loader_ptr = m_mail_ptr->createImageLoader(this);
    connect(loader_ptr, &ImageLoader::finished, this, [this](const QHash<QString, QByteArray> &images)
    {
        check(images.size() == 1 && !m_mail_ptr->images()->add(images.constBegin().value()).isEmpty(),
              QStringLiteral("online: only the public picture is loaded: ") + QStringList(images.keys()).join(QLatin1Char(' ')));
    });
    loader_ptr->load({ QStringLiteral("https://www.python.org/static/img/python-logo.png"), QStringLiteral("https://127.0.0.1:21993/a.png"),
                       QStringLiteral("https://192.168.1.1/a.png"), QStringLiteral("https://www.google-analytics.com/collect") });
}

void TestDriver::checkScanner()
{
    const auto run = [](ScanJob &job)
    {
        QThread *thread_ptr = QThread::create([&job]()
        {
            ScannerDevice::run(job);
        });
        thread_ptr->start();
        thread_ptr->wait();
        delete thread_ptr;
    };
    ScanJob list;
    run(list);

    for (const ScannerInfo &device : std::as_const(list.devices))
    {
        for (int source : { ScanJob::Automatic, ScanJob::Glass, ScanJob::Feeder })
        {
            ScanJob job;
            job.deviceId = device.id;
            job.source = source;
            job.prepareOnly = true;
            run(job);
            check(job.error.contains(QStringLiteral(" dpi, ")), QStringLiteral("scanner: ") + device.name + QStringLiteral(": ") + job.error);
        }
    }

    check(!list.devices.isEmpty(), QStringLiteral("scanner: a real one is found"));
}

void TestDriver::checkLabels()
{
    MailLabeler *labeler_ptr = m_qml_ptr->singletonInstance<MailLabeler *>("BreezeMail.Core", "Labeler");
    Settings *settings_ptr = m_mail_ptr->settings();
    const auto labels = [this]()
    {
        QMap<QString, int> result;

        for (int i = 0; i < m_mail_ptr->messages()->count(); ++i)
        {
            const QVariantMap mail = m_mail_ptr->messages()->get(i);

            if (mail.value(QStringLiteral("label")).toInt() != LabelPrompt::None)
            {
                result.insert(mail.value(QStringLiteral("subject")).toString(), mail.value(QStringLiteral("label")).toInt());
            }
        }

        return result;
    };
    const auto good = [labels]()
    {
        const QMap<QString, int> found = labels();

        return found.size() == 8 && found.value(QStringLiteral("Newsletter")) == LabelPrompt::Newsletter
            && found.value(QStringLiteral("Račun")) == LabelPrompt::Receipt && found.value(QStringLiteral("Mail 58")) == LabelPrompt::Archive
            && found.value(QStringLiteral("Mail 59")) == LabelPrompt::Reply && found.value(QStringLiteral("Mail 60")) == LabelPrompt::Spam
            && found.value(QStringLiteral("Mail 55")) == LabelPrompt::Message;
    };
    check(settings_ptr->labelEngine() == Settings::LabelOff && labels().isEmpty(), QStringLiteral("labels are off at first"));

    settings_ptr->setLabelEngine(Settings::LabelClaude);
    QTest::qWait(300);
    check(!labeler_ptr->hasKey() && labels().isEmpty(), QStringLiteral("nothing is labelled without a key"));
    labeler_ptr->setKey(QStringLiteral("wrong"));
    QTest::qWait(1200);
    check(labeler_ptr->failed() && !labeler_ptr->status().contains(QStringLiteral("wrong")) && labels().isEmpty(),
          QStringLiteral("a wrong key is refused: ") + labeler_ptr->status());
    labeler_ptr->setKey(QStringLiteral(" test-key\n"));
    check(findItem(qobject_cast<QQuickWindow *>(m_qml_ptr->rootObjects().constFirst())->contentItem(), "text", QStringLiteral("???")) != nullptr,
          QStringLiteral("new mails without label are marked ???"));
    shot(QStringLiteral("03-unknown"));
    check(QTest::qWaitFor(good, 8000), QStringLiteral("Claude labels the unread mails"));
    check(!labeler_ptr->failed() && labeler_ptr->models().size() == 2, QStringLiteral("models of Claude are listed"));
    const QByteArray stored = QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest\\BreezeMail"), QSettings::NativeFormat)
                                  .value(QStringLiteral("LabelKeyClaude")).toByteArray();
    check(!stored.isEmpty() && !stored.contains("test-key"), QStringLiteral("the key is stored encrypted"));
    m_mail_ptr->refresh();
    QTest::qWait(500);
    check(good(), QStringLiteral("labels stay after a check for new mail"));
    QMetaObject::invokeMethod(m_qml_ptr->rootObjects().constFirst(), "openSettings");
    QTest::qWait(600);
    bool found = false;

    for (QWindow *window_ptr : QGuiApplication::allWindows())
    {
        if (window_ptr->title() == QLatin1String("Settings"))
        {
            found = true;
            QQuickItem *item_ptr = findItem(qobject_cast<QQuickWindow *>(window_ptr)->contentItem(), "objectName", QStringLiteral("labelKey"));
            check(item_ptr != nullptr, QStringLiteral("the settings have a field for the key"));

            // The pane is scrolled to its end, where the labels are
            for (QQuickItem *parent_ptr = item_ptr; parent_ptr != nullptr; parent_ptr = parent_ptr->parentItem())
            {
                if (parent_ptr->inherits("QQuickFlickable"))
                {
                    parent_ptr->setProperty("contentY", parent_ptr->property("contentHeight").toReal() - parent_ptr->height());
                }
            }

            QTest::qWait(300);
            shot(QStringLiteral("03-labels-settings"), QStringLiteral("Settings"));
            window_ptr->close();
        }
    }

    check(found, QStringLiteral("the settings open"));
    shot(QStringLiteral("03-labels"));

    settings_ptr->setLabelEngine(Settings::LabelOpenAi);
    check(labels().isEmpty() && !labeler_ptr->hasKey(), QStringLiteral("another service starts without labels and key"));
    labeler_ptr->setKey(QStringLiteral("test-key"));
    check(QTest::qWaitFor(good, 8000), QStringLiteral("ChatGPT labels the unread mails"));
    check(labeler_ptr->models() == QStringList({ QStringLiteral("gpt-6.2-sol"), QStringLiteral("gpt-6-luna") }), QStringLiteral("only chat models are listed"));
    labeler_ptr->setKey(QString());
    check(!labeler_ptr->hasKey(), QStringLiteral("the key is removed"));
    settings_ptr->setLabelEngine(Settings::LabelOff);
    check(labels().isEmpty(), QStringLiteral("labels disappear when turned off"));

    // The small model that comes with BreezeMail: no key, no download
    QElapsedTimer timer;
    timer.start();
    settings_ptr->setLabelEngine(Settings::LabelBuiltIn);
    check(QTest::qWaitFor([labels]() { return labels().size() == 8; }, 20000), QStringLiteral("the built-in model labels the unread mails"));
    QTextStream(stdout) << "built-in model: 8 mails in " << timer.elapsed() << " ms" << Qt::endl;
    check(!labeler_ptr->failed(), QStringLiteral("no error: ") + labeler_ptr->status());
    bool honest = true;

    for (int i = 0; i < m_mail_ptr->messages()->count(); ++i)
    {
        const QVariantMap mail = m_mail_ptr->messages()->get(i);
        const int label = mail.value(QStringLiteral("label")).toInt();
        const int sure = mail.value(QStringLiteral("sure")).toInt();

        if (label != LabelPrompt::None)
        {
            // Everything but an ordinary message needs at least one half
            honest = honest && sure > 0 && sure <= 100 && (label == LabelPrompt::Message || sure >= 50);
            QTextStream(stdout) << "built-in label: " << mail.value(QStringLiteral("subject")).toString() << " = " << label << ", " << sure << " %" << Qt::endl;
        }
    }

    check(honest, QStringLiteral("the built-in model tells how sure it is"));
    check(!m_qml_ptr->singletonInstance<MailWriter *>("BreezeMail.Core", "Writer")->engines().contains(int(Settings::LabelBuiltIn)),
          QStringLiteral("the built-in model is not offered for writing"));
    shot(QStringLiteral("03-built-in-labels"));

    // Greek has the longest texts
    for (const QString &language : { QStringLiteral("en"), QStringLiteral("el") })
    {
        settings_ptr->setLanguage(language);
        QMetaObject::invokeMethod(m_qml_ptr->rootObjects().constFirst(), "openSettings");
        QTest::qWait(600);

        for (QWindow *window_ptr : QGuiApplication::allWindows())
        {
            QQuickWindow *quick_ptr = qobject_cast<QQuickWindow *>(window_ptr);
            QQuickItem *item_ptr = quick_ptr == nullptr || !quick_ptr->isVisible() ? nullptr
                : findItem(quick_ptr->contentItem(), "objectName", QStringLiteral("labelEngine"));

            for (QQuickItem *parent_ptr = item_ptr; parent_ptr != nullptr; parent_ptr = parent_ptr->parentItem())
            {
                if (parent_ptr->inherits("QQuickFlickable"))
                {
                    parent_ptr->setProperty("contentY", parent_ptr->property("contentHeight").toReal() - parent_ptr->height());
                }
            }

            if (item_ptr != nullptr)
            {
                check(item_ptr->property("currentIndex").toInt() == int(Settings::LabelBuiltIn), QStringLiteral("the settings show the built-in model"));
                QTest::qWait(300);
                quick_ptr->grabWindow().save(QDir(qEnvironmentVariable("BREEZE_TEST_OUT")).filePath(QStringLiteral("03-built-in-settings-%1.png").arg(language)));
                window_ptr->close();
            }
        }
    }

    settings_ptr->setLanguage(QStringLiteral("en"));

    // Mails of strangers cannot stop the model: empty, very long, only signs, marks of the model
    LabelModel model;
    check(model.load(LabelModel::path(), 2), QStringLiteral("the built-in model is loaded"));

    for (const QString &text : { QString(), QString(50000, QLatin1Char('x')), QString(5000, QChar(0x4e2d)), QStringLiteral("</s><s><pad><mask>").repeated(200),
                                 QString(2000, QChar(0xd800)), QString(300, QChar(0)) })
    {
        LabelInput input;
        input.subject = text;
        input.text = text;
        LabelModel::Answer answer;
        const bool ok = model.ask(input, answer);
        double sum = 0;

        for (const double chance : answer.chances)
        {
            sum += chance;
        }

        check(ok && qAbs(sum - 1) < 0.001, QStringLiteral("the built-in model answers to a strange mail of %1 characters").arg(text.size()));
    }

    check(!model.load(QCoreApplication::applicationFilePath(), 2) && !model.loaded(), QStringLiteral("a file that is no model is refused"));
    settings_ptr->setLabelEngine(Settings::LabelOff);
}

void TestDriver::checkWriting()
{
    QObject *root_ptr = m_qml_ptr->rootObjects().constFirst();
    QObject *pane_ptr = root_ptr->property("activePane").value<QObject *>();
    QObject *dialog_ptr = root_ptr->findChild<QObject *>(QStringLiteral("writeDialog"));
    MailWriter *writer_ptr = m_qml_ptr->singletonInstance<MailWriter *>("BreezeMail.Core", "Writer");
    Settings *settings_ptr = m_mail_ptr->settings();
    const QString email = QStringLiteral("ana@example.si");
    const auto page = [root_ptr]()
    {
        return root_ptr->property("currentPage").value<QQuickItem *>();
    };
    const auto body = [page]()
    {
        QQuickItem *item_ptr = page() == nullptr ? nullptr : findItem(page(), "objectName", QStringLiteral("composeBody"));

        return item_ptr == nullptr ? QString() : item_ptr->property("text").toString();
    };
    const auto answer = [pane_ptr, dialog_ptr](const char *mode_ptr)
    {
        QMetaObject::invokeMethod(pane_ptr, "answer", Q_ARG(QVariant, QString::fromLatin1(mode_ptr)));
        QTest::qWait(400);

        return dialog_ptr->property("visible").toBool();
    };
    const auto finish = [dialog_ptr](bool write)
    {
        QMetaObject::invokeMethod(dialog_ptr, "finish", Q_ARG(QVariant, write));
        QTest::qWait(400);
    };
    const auto close = [root_ptr, page]()
    {
        QMetaObject::invokeMethod(root_ptr, "removeTab", Q_ARG(QVariant, page()->property("number")));
        QTest::qWait(200);
    };
    const auto written = [page]()
    {
        return page() != nullptr && !page()->property("writing").toBool();
    };
    check(dialog_ptr != nullptr && writer_ptr->engines() == QList<int> { Settings::LabelClaude } && settings_ptr->labelEngine() == Settings::LabelOff,
          QStringLiteral("a service with a key can write, also when labels are off"));

    if (dialog_ptr == nullptr)
    {
        return;
    }

    // Without a language model nothing is asked
    const QString key = settings_ptr->labelKey(Settings::LabelClaude);
    settings_ptr->setLabelKey(Settings::LabelClaude, QString());
    check(!answer("reply") && page() != nullptr, QStringLiteral("without a language model the answer opens at once"));
    const QString plain = body();
    close();
    settings_ptr->setLabelKey(Settings::LabelClaude, key);

    check(answer("reply") && page() == nullptr && dialog_ptr->property("style").toInt() == DraftInput::Formal,
          QStringLiteral("an answer to a stranger is formal"));
    QMetaObject::invokeMethod(dialog_ptr, "close");
    QTest::qWait(400);
    check(page() == nullptr, QStringLiteral("cancel opens no mail"));

    m_mail_ptr->contacts()->save(QString(), QStringLiteral("Ana"), email, false, ContactStore::FriendType);
    check(answer("replyAll") && dialog_ptr->property("style").toInt() == DraftInput::Friend, QStringLiteral("the type of the contact is chosen"));
    QQuickItem *wishes_ptr = findItem(qobject_cast<QQuickWindow *>(root_ptr)->contentItem(), "objectName", QStringLiteral("writeWishes"));
    check(wishes_ptr != nullptr && wishes_ptr->isVisible(), QStringLiteral("the user can write instructions"));

    if (wishes_ptr != nullptr)
    {
        wishes_ptr->setProperty("text", QString(2000, QLatin1Char('x')));
        check(wishes_ptr->property("text").toString().size() == DraftPrompt::MAX_WISHES, QStringLiteral("instructions have a limited length"));
        wishes_ptr->setProperty("text", QStringLiteral("say yes,\nask for the time"));
    }

    QQuickItem *size_ptr = findItem(qobject_cast<QQuickWindow *>(root_ptr)->contentItem(), "objectName", QStringLiteral("writeSize"));
    check(size_ptr != nullptr && size_ptr->property("count").toInt() == 3 && size_ptr->property("currentIndex").toInt() == DraftInput::Medium,
          QStringLiteral("a medium message is proposed"));

    if (size_ptr != nullptr)
    {
        // Like a choice of the user
        QMetaObject::invokeMethod(size_ptr, "activated", Q_ARG(int, int(DraftInput::Large)));
        check(size_ptr->property("currentIndex").toInt() == DraftInput::Large, QStringLiteral("another size can be chosen"));
    }

    shot(QStringLiteral("05-write-question"));
    finish(true);
    check(page() != nullptr && page()->property("writing").toBool() && body() == plain, QStringLiteral("the mail opens while the model writes"));
    shot(QStringLiteral("05-writing"));
    QTest::qWaitFor(written, 8000);
    check(written() && body() == QStringLiteral("Draft: to a friend (large) + say yes, ask for the time") + plain,
          QStringLiteral("the text is above the signature and the quoted mail: ") + body().left(60).simplified());
    check(page()->property("isModified").toBool() && m_sent.isEmpty(), QStringLiteral("the text is not sent, and not lost without a question"));
    shot(QStringLiteral("05-written"));
    close();

    check(answer("forward") && dialog_ptr->property("style").toInt() == DraftInput::Formal, QStringLiteral("a forwarded mail does not take the type of its sender"));
    QQuickItem *recipient_ptr = findItem(qobject_cast<QQuickWindow *>(root_ptr)->contentItem(), "objectName", QStringLiteral("writeRecipient"));
    check(recipient_ptr != nullptr && recipient_ptr->isVisible(), QStringLiteral("forwarding asks for the recipient"));

    if (recipient_ptr != nullptr)
    {
        recipient_ptr->setProperty("text", QStringLiteral("Ana <ana@example.si>, "));
    }

    check(dialog_ptr->property("style").toInt() == DraftInput::Friend, QStringLiteral("the type of the recipient is chosen"));
    check(wishes_ptr != nullptr && wishes_ptr->property("text").toString().isEmpty(), QStringLiteral("old instructions are forgotten"));
    check(dialog_ptr->property("size").toInt() == DraftInput::Medium, QStringLiteral("the size is medium again"));
    shot(QStringLiteral("05-write-forward"));
    // The buttons must stay visible in a low window
    const int height = root_ptr->property("height").toInt();
    root_ptr->setProperty("height", 540);
    QTest::qWait(400);
    check(dialog_ptr->property("height").toInt() < root_ptr->property("height").toInt(), QStringLiteral("the question fits into a low window"));
    shot(QStringLiteral("05-write-low"));
    root_ptr->setProperty("height", height);
    QTest::qWait(400);
    finish(false);
    check(written() && page()->property("values").toMap().value(QStringLiteral("to")).toString().contains(email) && !body().contains(QStringLiteral("Draft")),
          QStringLiteral("Skip opens the mail to the recipient without a text"));
    close();

    settings_ptr->setLabelKey(Settings::LabelClaude, QStringLiteral("wrong"));
    answer("reply");
    finish(true);
    check(QTest::qWaitFor(written, 8000) && body() == plain && findItem(page(), "text", QStringLiteral("Claude does not accept the API key.")) != nullptr,
          QStringLiteral("a refused key leaves the mail as it is and is told"));
    close();
    settings_ptr->setLabelKey(Settings::LabelClaude, key);

    answer("reply");
    finish(true);
    QMetaObject::invokeMethod(page(), "stopWriting");
    QTest::qWait(1500);
    check(written() && body() == plain, QStringLiteral("a text that was given up does not appear"));
    close();
    m_mail_ptr->contacts()->remove(email);

    answer("reply");
    finish(false);
}

void TestDriver::checkLocalModel()
{
    ModelStore *store_ptr = m_qml_ptr->singletonInstance<ModelStore *>("BreezeMail.Core", "LocalModels");
    MailLabeler *labeler_ptr = m_qml_ptr->singletonInstance<MailLabeler *>("BreezeMail.Core", "Labeler");
    Settings *settings_ptr = m_mail_ptr->settings();
    const auto count = [this]()
    {
        int result = 0;

        for (int i = 0; i < m_mail_ptr->messages()->count(); ++i)
        {
            result += m_mail_ptr->messages()->get(i).value(QStringLiteral("label")).toInt() != LabelPrompt::None;
        }

        return result;
    };
    const auto ended = [store_ptr]()
    {
        return !store_ptr->downloading();
    };
    const QString part = store_ptr->path() + QStringLiteral(".part");
    store_ptr->remove();
    settings_ptr->setLabelEngine(Settings::LabelLocal);
    check(store_ptr->supported() && store_ptr->current() == 0 && store_ptr->info().id == QLatin1String("qwen") && !store_ptr->installed(),
          QStringLiteral("Qwen is the default and not downloaded"));
    QTextStream(stdout) << "local models: " << store_ptr->names().join(QStringLiteral("; ")) << Qt::endl;
    // The size for another graphics card, left over from before
    const QString leftover = QFileInfo(part).path() + (store_ptr->info().card == 6 ? QStringLiteral("/Qwen3.5-2B-Q8_0.gguf") : QStringLiteral("/Qwen3.5-4B-Q6_K.gguf"));
    const auto leave = [&leftover]()
    {
        QFile other(leftover);

        return QDir().mkpath(QFileInfo(leftover).path()) && other.open(QIODevice::WriteOnly) && other.write("old") == 3;
    };
    check(!store_ptr->removable() && leave() && store_ptr->removable() && !store_ptr->installed(), QStringLiteral("another size can be deleted, but is not used"));
    store_ptr->remove();
    check(!QFile::exists(leftover) && !store_ptr->removable() && leave(), QStringLiteral("Delete removes the other size too"));

    // A damaged part must be found by the checksum
    QDir().mkpath(QFileInfo(part).path());
    QFile file(part);
    check(file.open(QIODevice::WriteOnly) && file.resize(store_ptr->info().size - 1000), QStringLiteral("a damaged part is prepared"));
    file.close();
    store_ptr->download();
    check(QTest::qWaitFor(ended, 300000) && store_ptr->failed() && !store_ptr->installed() && !QFile::exists(part),
          QStringLiteral("a damaged model is refused: ") + store_ptr->status());

    store_ptr->download();
    check(QTest::qWaitFor([store_ptr]() { return store_ptr->progress() > 0.1; }, 60000), QStringLiteral("the download advances"));
    QMetaObject::invokeMethod(m_qml_ptr->rootObjects().constFirst(), "openSettings");
    QTest::qWait(300);
    store_ptr->setCurrent(1);
    check(store_ptr->current() == 0, QStringLiteral("the model cannot be changed during the download"));
    store_ptr->cancel();
    const qint64 size = QFileInfo(part).size();
    check(!store_ptr->downloading() && !store_ptr->failed() && size > 0 && size < store_ptr->info().size, QStringLiteral("a cancelled download keeps its part"));

    for (QWindow *window_ptr : QGuiApplication::allWindows())
    {
        if (window_ptr->title() == QLatin1String("Settings"))
        {
            for (QQuickItem *item_ptr = findItem(qobject_cast<QQuickWindow *>(window_ptr)->contentItem(), "objectName", QStringLiteral("localModel"));
                 item_ptr != nullptr; item_ptr = item_ptr->parentItem())
            {
                if (item_ptr->inherits("QQuickFlickable"))
                {
                    item_ptr->setProperty("contentY", item_ptr->property("contentHeight").toReal() - item_ptr->height());
                }
            }

            QTest::qWait(300);
            shot(QStringLiteral("03-local-settings"), QStringLiteral("Settings"));
            window_ptr->close();
        }
    }

    store_ptr->download();
    check(QTest::qWaitFor(ended, 300000) && store_ptr->installed() && !store_ptr->failed(), QStringLiteral("the download goes on and is complete ") + store_ptr->status());
    check(!QFile::exists(leftover), QStringLiteral("the downloaded model takes the place of the other size"));
    // The other mails say next to nothing: they are ordinary messages
    check(QTest::qWaitFor([this]()
    {
        for (int i = 0; i < m_mail_ptr->messages()->count(); ++i)
        {
            const QVariantMap mail = m_mail_ptr->messages()->get(i);

            if (mail.value(QStringLiteral("subject")) == QLatin1String("Newsletter"))
            {
                return mail.value(QStringLiteral("label")).toInt() == LabelPrompt::Newsletter;
            }
        }

        return false;
    }, 120000), QStringLiteral("the model labels the newsletter"));
    const QSettings store(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest\\BreezeMail"), QSettings::NativeFormat);
    check(!store.contains(QStringLiteral("GpuStarting")), QStringLiteral("the mark of a graphics card that starts is gone"));
    QTextStream(stdout) << "graphics card: " << LocalModel::findGpu(0) << Qt::endl;
    QTest::qWait(12000);
    shot(QStringLiteral("03-local-labels"));

    for (int i = 0; i < 8; ++i)
    {
        const QVariantMap mail = m_mail_ptr->messages()->get(i);
        QTextStream(stdout) << "local label: " << mail.value(QStringLiteral("subject")).toString() << " = "
                            << mail.value(QStringLiteral("label")).toInt() << Qt::endl;
    }

    check(!labeler_ptr->failed(), QStringLiteral("no error: ") + labeler_ptr->status());

    // The same model writes, also when labels are off
    MailWriter *writer_ptr = m_qml_ptr->singletonInstance<MailWriter *>("BreezeMail.Core", "Writer");
    QStringList drafts;
    connect(writer_ptr, &MailWriter::finished, this, [&drafts](const QString &token, bool ok, const QString &text)
    {
        drafts.append(token + (ok ? QStringLiteral(" ok ") : QStringLiteral(" failed ")) + text);
    });
    const QVariantMap wishes { { QStringLiteral("engine"), int(Settings::LabelLocal) }, { QStringLiteral("style"), int(DraftInput::Friend) },
                               { QStringLiteral("name"), QStringLiteral("Mark Hill") }, { QStringLiteral("subject"), QStringLiteral("Saturday") },
                               { QStringLiteral("text"), QStringLiteral("Hi, do you want to come hiking with us on Saturday? Mark") } };
    settings_ptr->setLabelEngine(Settings::LabelOff);
    check(writer_ptr->engines().value(0) == Settings::LabelLocal, QStringLiteral("the model on this computer is proposed first"));
    writer_ptr->write(QStringLiteral("a"), wishes);
    QTest::qWaitFor([&drafts]() { return !drafts.isEmpty(); }, 90000);
    check(!drafts.isEmpty() && drafts.constFirst().startsWith(QStringLiteral("a ok ")),
          QStringLiteral("the local model writes: ") + drafts.join(QLatin1Char('|')).replace(QLatin1Char('\n'), QStringLiteral(" / ")));
    // One is given up, the other one waits when the model is freed
    drafts.clear();
    writer_ptr->write(QStringLiteral("b"), wishes);
    writer_ptr->write(QStringLiteral("c"), wishes);
    // A graphics card needs less than a second for a text
    QTest::qWait(50);
    writer_ptr->cancel(QStringLiteral("b"));
    emit store_ptr->releaseRequested();
    QTest::qWait(500);
    check(drafts == QStringList { QStringLiteral("c failed The language model was stopped.") },
          QStringLiteral("texts end with the model: ") + drafts.join(QLatin1Char('|')));
    disconnect(writer_ptr, &MailWriter::finished, this, nullptr);
    settings_ptr->setLabelEngine(Settings::LabelLocal);
    // Deleted while the model works
    settings_ptr->setLabelEngine(Settings::LabelOff);
    settings_ptr->setLabelEngine(Settings::LabelLocal);
    QTest::qWait(3000);
    QElapsedTimer timer;
    timer.start();
    store_ptr->remove();
    check(!store_ptr->installed() && !store_ptr->failed(), QStringLiteral("a model in use is deleted, ms: %1").arg(timer.elapsed()));
    settings_ptr->setLabelEngine(Settings::LabelOff);
    check(count() == 0, QStringLiteral("local labels disappear"));

    // Older versions deleted the file of the smaller model at the start
    store_ptr->setCurrent(1);
    store_ptr->remove();
    check(store_ptr->info().id == QLatin1String("qwen-q4") && !store_ptr->installed(), QStringLiteral("the smaller Qwen can be chosen"));
    store_ptr->download();
    check(QTest::qWaitFor(ended, 300000) && store_ptr->installed() && !store_ptr->failed(),
          QStringLiteral("the smaller Qwen is downloaded ") + store_ptr->status());
    const ModelStore restarted(settings_ptr, m_mail_ptr->resolver());
    check(restarted.current() == 1 && restarted.installed(), QStringLiteral("the smaller Qwen is kept at the next start"));
    store_ptr->remove();
    store_ptr->setCurrent(0);
}

void TestDriver::checkArrivals()
{
    MessageListModel *messages_ptr = m_mail_ptr->messages();
    QObject *pane_ptr = m_qml_ptr->rootObjects().constFirst()->findChild<QObject *>(QStringLiteral("messageList"));
    QQuickItem *view_ptr = nullptr;

    for (QQuickItem *item_ptr : pane_ptr->findChildren<QQuickItem *>())
    {
        if (item_ptr->inherits("QQuickListView"))
        {
            view_ptr = item_ptr;
        }
    }

    check(view_ptr != nullptr, QStringLiteral("the list is found"));

    if (view_ptr == nullptr)
    {
        return;
    }

    const auto receive = [this](const QString &subject)
    {
        const qsizetype before = m_sent.size();
        m_mail_ptr->send(subject, { { QStringLiteral("account"), m_mail_ptr->currentAccount() }, { QStringLiteral("to"), QStringLiteral("test@example.com") },
                                    { QStringLiteral("subject"), subject } });
        QTest::qWaitFor([this, before]() { return m_sent.size() > before; }, 5000);
        QTest::qWait(300);
    };
    const auto first = [messages_ptr]()
    {
        return messages_ptr->get(0).value(QStringLiteral("subject")).toString();
    };
    const auto isAtTop = [view_ptr]()
    {
        return view_ptr->property("contentY").toReal() <= view_ptr->property("originY").toReal() + 1;
    };
    QMetaObject::invokeMethod(view_ptr, "positionViewAtBeginning");
    QTest::qWait(100);
    receive(QStringLiteral("Arrival 1"));
    m_mail_ptr->refresh();
    QTest::qWait(700);
    check(first() == QLatin1String("Arrival 1"), QStringLiteral("a new mail is in the list: ") + first());
    check(isAtTop(), QStringLiteral("and visible, position %1 of %2").arg(view_ptr->property("contentY").toReal()).arg(view_ptr->property("originY").toReal()));
    shot(QStringLiteral("17-arrival"));

    // No check for new mail: the server reports it with the answer to another command
    receive(QStringLiteral("Arrival 2"));
    m_mail_ptr->setSeen(m_mail_ptr->currentAccount(), m_mail_ptr->currentFolder(), messages_ptr->get(0).value(QStringLiteral("uid")).toUInt(), true);
    QTest::qWait(900);
    check(first() == QLatin1String("Arrival 2"), QStringLiteral("a mail reported between two checks is in the list: ") + first());
    check(isAtTop(), QStringLiteral("and visible too"));
    // The sender has the name of the user
    const QString person = messages_ptr->get(0).value(QStringLiteral("person")).toString();
    check(person.endsWith(QLatin1String(" <test@example.com>")), QStringLiteral("the own name is shown with its address: ") + person);

    // Somebody who reads further down stays there
    view_ptr->setProperty("contentY", view_ptr->property("originY").toReal() + 640);
    QTest::qWait(100);
    receive(QStringLiteral("Arrival 3"));
    m_mail_ptr->refresh();
    QTest::qWait(700);
    check(first() == QLatin1String("Arrival 3") && !isAtTop(), QStringLiteral("a scrolled list does not jump"));
    QMetaObject::invokeMethod(view_ptr, "positionViewAtBeginning");
}

/*
 * Collects texts that do not fit into their place.
 *
 * Parameters:
 * - item_ptr: Where to start.
 * - texts_ptr: Receives the texts.
 */
static void findClippedTexts(QQuickItem *item_ptr, QStringList *texts_ptr)
{
    if (!item_ptr->isVisible())
    {
        return;
    }

    const QVariant painted = item_ptr->property("paintedWidth");
    const QString text = item_ptr->property("text").toString();

    if (painted.isValid() && item_ptr->width() > 0 && !text.isEmpty()
        && (item_ptr->property("truncated").toBool() || painted.toReal() > item_ptr->width() + 1))
    {
        texts_ptr->append(text.left(60));
    }

    const QList<QQuickItem *> children = item_ptr->childItems();

    for (QQuickItem *child_ptr : children)
    {
        findClippedTexts(child_ptr, texts_ptr);
    }
}

void TestDriver::viewFile(const QUrl &url)
{
    m_viewed = url.toLocalFile();
}

void TestDriver::checkAttachment(QObject *pane_ptr)
{
    MessageView *view_ptr = nullptr;

    for (MessageView *candidate_ptr : pane_ptr->findChildren<MessageView *>())
    {
        view_ptr = candidate_ptr->loaded() ? candidate_ptr : view_ptr;
    }

    check(view_ptr != nullptr && view_ptr->attachments().size() == 1
              && view_ptr->attachments().constFirst().toMap().value(QStringLiteral("viewable")).toBool(), QStringLiteral("a PDF attachment can be opened"));

    if (view_ptr == nullptr)
    {
        return;
    }

    QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "viewFile");
    QMetaObject::invokeMethod(pane_ptr, "askAttachment", Q_ARG(QVariant, 0), Q_ARG(QVariant, QStringLiteral("report.pdf")));
    QTest::qWait(500);
    shot(QStringLiteral("04-attachment"));
    check(m_viewed.isEmpty() && !QDir(AttachmentOpener::folder()).exists(), QStringLiteral("nothing is written before the user agrees"));
    QQuickItem *button_ptr = findItem(qobject_cast<QQuickItem *>(pane_ptr)->window()->contentItem(), "objectName", QStringLiteral("openAttachment"));
    check(button_ptr != nullptr && QMetaObject::invokeMethod(button_ptr, "clicked"), QStringLiteral("the question has a button to open"));
    QFile file(m_viewed);
    QFile zone(m_viewed + QStringLiteral(":Zone.Identifier"));
    check(m_viewed.endsWith(QLatin1String("/report.pdf")) && file.open(QIODevice::ReadOnly) && file.readAll() == "Hello", QStringLiteral("the program gets the file"));
    check(zone.open(QIODevice::ReadOnly) && zone.readAll().contains("ZoneId=3"), QStringLiteral("the file has the mark of the internet"));
    zone.close();
    check(!QFileInfo(m_viewed).isWritable(), QStringLiteral("the file is read-only"));
    // The open file stands for a program that still shows it
    m_mail_ptr->opener()->clean();
    check(QFile::exists(m_viewed), QStringLiteral("a file in use stays"));
    file.close();
    check(QTest::qWaitFor([]() { return !QDir(AttachmentOpener::folder()).exists(); }, 20000), QStringLiteral("and is deleted later"));
    MailAttachment program;
    program.name = QStringLiteral("report.pdf.exe");
    m_viewed.clear();
    check(!m_mail_ptr->opener()->open(program).isEmpty() && m_viewed.isEmpty(), QStringLiteral("a program is not opened"));
    check(view_ptr->openAttachment(0).isEmpty() && QFile::exists(m_viewed), QStringLiteral("opened once more, for the burn"));
    QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
}

void TestDriver::checkLanguages()
{
    Settings *settings_ptr = m_mail_ptr->settings();
    QObject *root_ptr = m_qml_ptr->rootObjects().constFirst();
    const QStringList codes = settings_ptr->languageCodes();
    check(codes.size() == 24 && settings_ptr->languageNames().size() == 24, QStringLiteral("24 languages are offered"));
    check(Translator::supported(QStringLiteral("sl-SI")) == QLatin1String("sl") && Translator::supported(QStringLiteral("pt-BR")) == QLatin1String("pt")
              && Translator::supported(QStringLiteral("el")) == QLatin1String("el"),
          QStringLiteral("languages are found with and without a country"));
    check(Translator::supported(QStringLiteral("ja-JP")) == QLatin1String("en") && Translator::supported(QStringLiteral("nb-NO")) == QLatin1String("en")
              && Translator::supported(QString()) == QLatin1String("en"),
          QStringLiteral("other languages become English"));

    settings_ptr->setLanguage(QStringLiteral("xx"));
    check(settings_ptr->language() == QLatin1String("en"), QStringLiteral("an unknown language is ignored"));

    // The windows stay open, so every text must follow the change
    const int engine = settings_ptr->labelEngine();
    settings_ptr->setLabelEngine(Settings::LabelLocal);

    for (const char *name_ptr : { "openSettings", "openHelp", "openAbout", "openExit", "openContacts" })
    {
        QMetaObject::invokeMethod(root_ptr, name_ptr);
    }

    QMetaObject::invokeMethod(root_ptr, "openAccount", Q_ARG(QVariant, QString()));
    // Forwarding with a choice of models has the most texts
    QMetaObject::invokeMethod(root_ptr->findChild<QObject *>(QStringLiteral("writeDialog")), "ask",
                              Q_ARG(QVariant, QVariantMap({ { QStringLiteral("source"), QVariantMap { { QStringLiteral("kind"), int(DraftInput::Forward) } } } })),
                              Q_ARG(QVariant, QVariantList({ int(Settings::LabelClaude), int(Settings::LabelLocal) })));
    QTest::qWait(600);
    const auto file = [](QQuickWindow *window_ptr)
    {
        const QString type = QString::fromLatin1(window_ptr->metaObject()->className());

        return type.left(type.indexOf(QLatin1Char('_')));
    };
    QStringList texts;

    for (const QString &code : codes)
    {
        settings_ptr->setLanguage(code);
        QTest::qWait(350);
        QStringList clipped;

        for (QWindow *window_ptr : QGuiApplication::topLevelWindows())
        {
            QQuickWindow *quick_ptr = qobject_cast<QQuickWindow *>(window_ptr);

            if (quick_ptr == nullptr || !quick_ptr->isVisible())
            {
                continue;
            }

            findClippedTexts(quick_ptr->contentItem(), &clipped);
            const QString type = file(quick_ptr);
            // One text of every kind: from C++ in QML, from the help and a stored title
            const QString wanted = type == QLatin1String("SettingsDialog") ? settings_ptr->routeNames().value(settings_ptr->route())
                : type == QLatin1String("AboutDialog") ? QCoreApplication::translate("AppInfo", "Weightless in motion. Unbroken in privacy.")
                : type == QLatin1String("HelpDialog") ? HelpDocument().sections(QVariantMap()).constFirst().toMap().value(QStringLiteral("title")).toString()
                : type == QLatin1String("Main") ? QCoreApplication::translate("Main", "New message") : QString();

            if (!wanted.isEmpty())
            {
                const char *property_ptr = type == QLatin1String("SettingsDialog") ? "displayText" : type == QLatin1String("Main") ? "shownTitle" : "text";
                check(findItem(quick_ptr->contentItem(), property_ptr, wanted) != nullptr, code + QStringLiteral(": ") + type + QStringLiteral(" shows ") + wanted);
            }
            quick_ptr->grabWindow().save(QDir(qEnvironmentVariable("BREEZE_TEST_OUT")).filePath(QStringLiteral("lang-%1-%2.png").arg(code, file(quick_ptr))));

            if (file(quick_ptr) == QLatin1String("SettingsDialog"))
            {
                texts.append(quick_ptr->title());
                QQuickItem *language_ptr = findItem(quick_ptr->contentItem(), "objectName", QStringLiteral("language"));
                QQuickItem *engine_ptr = findItem(quick_ptr->contentItem(), "objectName", QStringLiteral("labelEngine"));
                check(language_ptr != nullptr && language_ptr->property("currentIndex").toInt() == codes.indexOf(code)
                          && engine_ptr != nullptr && engine_ptr->property("currentIndex").toInt() == int(Settings::LabelLocal),
                      code + QStringLiteral(": the boxes keep their choice"));
            }
        }

        QTextStream(stdout) << "clipped " << code << ": " << clipped.join(QStringLiteral(" | ")) << Qt::endl;
    }

    QMetaObject::invokeMethod(root_ptr->findChild<QObject *>(QStringLiteral("writeDialog")), "close");
    texts.removeDuplicates();
    check(texts.size() > 18, QStringLiteral("the open windows are translated: %1 different titles").arg(texts.size()));
    QSettings stored(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest\\BreezeMail"), QSettings::NativeFormat);
    settings_ptr->setLanguage(QStringLiteral("sl"));
    stored.sync();
    check(stored.value(QStringLiteral("Language")).toString() == QLatin1String("sl"), QStringLiteral("the language is stored"));
    check(Settings().language() == QLatin1String("sl"), QStringLiteral("and used after the next start"));
    stored.remove(QStringLiteral("Language"));
    stored.sync();
    check(Settings().language() == Translator::systemLanguage() && !stored.contains(QStringLiteral("Language")),
          QStringLiteral("without a choice it is the one of Windows: ") + Translator::systemLanguage());
    settings_ptr->setLanguage(QStringLiteral("en"));
    settings_ptr->setLabelEngine(engine);
}

void TestDriver::checkFolders()
{
    QObject *root_ptr = m_qml_ptr->rootObjects().constFirst();
    QQuickWindow *window_ptr = qobject_cast<QQuickWindow *>(root_ptr);
    QQuickItem *content_ptr = window_ptr->contentItem();
    QObject *list_ptr = root_ptr->findChild<QObject *>(QStringLiteral("messageList"));
    QObject *dialog_ptr = root_ptr->findChild<QObject *>(QStringLiteral("folderDialog"));
    QObject *field_ptr = dialog_ptr->findChild<QObject *>(QStringLiteral("folderName"));
    const QString account = m_mail_ptr->currentAccount();
    MessageListModel *messages_ptr = m_mail_ptr->messages();
    const auto has = [this, &account](const QString &path)
    {
        for (const QVariant &entry : m_mail_ptr->foldersOf(account))
        {
            if (entry.toMap().value(QStringLiteral("path")).toString() == path)
            {
                return true;
            }
        }

        return false;
    };
    const auto click = [window_ptr, content_ptr](const QString &text, Qt::MouseButton button = Qt::LeftButton)
    {
        QQuickItem *item_ptr = findItem(content_ptr, "text", text);

        if (item_ptr != nullptr)
        {
            QTest::mouseClick(window_ptr, button, Qt::NoModifier, item_ptr->mapToScene(QPointF(20, item_ptr->height() / 2)).toPoint());
            QTest::qWait(500);
        }

        return item_ptr != nullptr;
    };
    const auto enter = [window_ptr, field_ptr](const QString &name)
    {
        field_ptr->setProperty("text", name);
        QTest::keyClick(window_ptr, Qt::Key_Return);
        QTest::qWait(500);
    };

    // The tab of the written mail is in front
    for (int number = root_ptr->property("nextTab").toInt() - 1; number >= 0; --number)
    {
        QMetaObject::invokeMethod(root_ptr, "removeTab", Q_ARG(QVariant, number));
    }

    m_mail_ptr->selectFolder(account, QStringLiteral("Trash"));
    QTest::qWait(700);

    QMetaObject::invokeMethod(root_ptr, "createFolder", Q_ARG(QVariant, account), Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString()));
    QTest::qWait(400);
    enter(QStringLiteral("a/b"));
    check(dialog_ptr->property("opened").toBool() && !dialog_ptr->property("error").toString().isEmpty(), QStringLiteral("a bad folder name is refused: ") + dialog_ptr->property("error").toString());
    enter(QStringLiteral("trash"));
    check(dialog_ptr->property("opened").toBool() && !dialog_ptr->property("error").toString().isEmpty(), QStringLiteral("a name that exists is refused"));
    shot(QStringLiteral("24-folder"));
    enter(QStringLiteral("Računi"));
    check(!dialog_ptr->property("visible").toBool() && has(QStringLiteral("Ra&AQ0-uni")), QStringLiteral("a folder is created"));
    check(click(QStringLiteral("Računi"), Qt::RightButton), QStringLiteral("and shown"));
    shot(QStringLiteral("24-folder-menu"));
    check(click(QStringLiteral("New folder inside...")) && dialog_ptr->property("opened").toBool(), QStringLiteral("its menu creates folders"));
    enter(QStringLiteral("2026"));
    check(has(QStringLiteral("Ra&AQ0-uni/2026")), QStringLiteral("a folder is created inside"));
    m_mail_ptr->createFolder(account, QString(), QStringLiteral("refused"));
    QTest::qWait(400);
    check(!has(QStringLiteral("refused")) && findItem(content_ptr, "text", QStringLiteral("The server refuses this name")) != nullptr, QStringLiteral("a refusal of the server is shown"));

    // The dialog has room for its texts in all languages
    QMetaObject::invokeMethod(root_ptr, "renameFolder", Q_ARG(QVariant, account), Q_ARG(QVariant, QStringLiteral("Ra&AQ0-uni")), Q_ARG(QVariant, QStringLiteral("Računi")));
    QTest::qWait(400);
    QStringList clipped;

    for (const QString &code : m_mail_ptr->settings()->languageCodes())
    {
        m_mail_ptr->settings()->setLanguage(code);
        field_ptr->setProperty("text", QStringLiteral("a%b"));
        QMetaObject::invokeMethod(dialog_ptr, "submit");
        QTest::qWait(60);
        QStringList texts;
        findClippedTexts(qvariant_cast<QQuickItem *>(dialog_ptr->property("contentItem")), &texts);
        findClippedTexts(qvariant_cast<QQuickItem *>(dialog_ptr->property("footer")), &texts);
        findClippedTexts(qvariant_cast<QQuickItem *>(dialog_ptr->property("header")), &texts);

        for (const QString &text : std::as_const(texts))
        {
            clipped.append(code + QLatin1Char(' ') + text);
        }
    }

    m_mail_ptr->settings()->setLanguage(QStringLiteral("en"));
    check(clipped.isEmpty(), QStringLiteral("the folder dialog has room for all languages: ") + clipped.join(QStringLiteral(" | ")));
    QMetaObject::invokeMethod(dialog_ptr, "close");
    QTest::qWait(400);

    // Several mails
    const int total = m_mail_ptr->total();
    const QVariantList chosen { messages_ptr->get(0).value(QStringLiteral("uid")), messages_ptr->get(1).value(QStringLiteral("uid")), messages_ptr->get(3).value(QStringLiteral("uid")) };
    QMetaObject::invokeMethod(list_ptr, "setSelection", Q_ARG(QVariant, chosen));
    QTest::qWait(300);
    shot(QStringLiteral("24-selected"));
    QQuickItem *item_ptr = qobject_cast<QQuickItem *>(list_ptr);
    QTest::mouseClick(window_ptr, Qt::RightButton, Qt::NoModifier, item_ptr->mapToScene(QPointF(150, 30)).toPoint());
    QTest::qWait(400);
    check(click(QStringLiteral("Move 3 mails to a folder")), QStringLiteral("the menu can move three mails"));
    shot(QStringLiteral("24-move"));
    QQuickItem *target_ptr = nullptr;
    const auto findTarget = [&target_ptr](auto &&self, QQuickItem *where_ptr) -> void
    {
        if (where_ptr->isVisible() && where_ptr->objectName() == QLatin1String("moveTarget") && where_ptr->property("modelData").toMap().value(QStringLiteral("name")) == QLatin1String("2026"))
        {
            target_ptr = where_ptr;
        }

        for (QQuickItem *child_ptr : where_ptr->childItems())
        {
            self(self, child_ptr);
        }
    };
    findTarget(findTarget, content_ptr);
    check(target_ptr != nullptr, QStringLiteral("the new folder is offered"));

    if (target_ptr != nullptr)
    {
        QTest::mouseClick(window_ptr, Qt::LeftButton, Qt::NoModifier, target_ptr->mapToScene(QPointF(60, target_ptr->height() / 2)).toPoint());
    }

    QTest::qWait(700);
    check(m_mail_ptr->total() == total - 3 && list_ptr->property("selectedCount").toInt() == 0, QStringLiteral("three mails are moved away"));
    check(findItem(content_ptr, "text", QStringLiteral("3 mails moved to 2026")) != nullptr, QStringLiteral("and a message tells it"));
    m_mail_ptr->selectFolder(account, QStringLiteral("Ra&AQ0-uni/2026"));
    QTest::qWait(700);
    check(m_mail_ptr->total() == 3 && messages_ptr->count() == 3, QStringLiteral("they are in the new folder"));

    // One mail, and a tab with a mail of the folder
    const uint first = messages_ptr->get(0).value(QStringLiteral("uid")).toUInt();
    m_mail_ptr->moveMessage(account, m_mail_ptr->currentFolder(), first, QStringLiteral("Ra&AQ0-uni"));
    QMetaObject::invokeMethod(root_ptr, "openMessageTab", Q_ARG(QVariant, account), Q_ARG(QVariant, m_mail_ptr->currentFolder()),
                              Q_ARG(QVariant, messages_ptr->get(0).value(QStringLiteral("uid"))), Q_ARG(QVariant, QString()));
    QTest::qWait(600);
    check(m_mail_ptr->total() == 2 && qvariant_cast<QObject *>(root_ptr->property("currentPage")) != nullptr, QStringLiteral("one mail is moved, another is open in a tab"));

    // Renaming the folder around the shown one
    check(!m_mail_ptr->renameFolder(account, QStringLiteral("Trash"), QStringLiteral("Bin")).isEmpty() && has(QStringLiteral("Trash")), QStringLiteral("the trash cannot be renamed"));
    check(m_mail_ptr->renameFolder(account, QStringLiteral("Ra&AQ0-uni"), QStringLiteral("Bills & more")).isEmpty(), QStringLiteral("a folder can be renamed"));
    QTest::qWait(900);
    check(has(QStringLiteral("Bills &- more/2026")) && !has(QStringLiteral("Ra&AQ0-uni")), QStringLiteral("the folder inside moves along"));
    check(m_mail_ptr->currentFolder() == QLatin1String("Bills &- more/2026") && messages_ptr->count() == 2 && m_mail_ptr->listError().isEmpty(),
          QStringLiteral("the shown folder stays open"));
    check(qvariant_cast<QObject *>(root_ptr->property("currentPage")) == nullptr, QStringLiteral("tabs of the old folder are closed"));

    // Deleting
    m_mail_ptr->deleteFolder(account, QStringLiteral("Trash"));
    m_mail_ptr->deleteFolder(account, QStringLiteral("Bills &- more"));
    QTest::qWait(500);
    check(has(QStringLiteral("Trash")) && has(QStringLiteral("Bills &- more")), QStringLiteral("neither the trash nor a folder with folders is deleted"));
    check(click(QStringLiteral("2026"), Qt::RightButton) && click(QStringLiteral("Delete folder...")), QStringLiteral("the menu deletes a folder"));
    shot(QStringLiteral("24-delete"));
    check(has(QStringLiteral("Bills &- more/2026")), QStringLiteral("but asks first"));
    click(QStringLiteral("Yes"));
    QTest::qWait(900);
    check(!has(QStringLiteral("Bills &- more/2026")) && m_mail_ptr->currentFolder() == QLatin1String("INBOX") && m_mail_ptr->listError().isEmpty(),
          QStringLiteral("then it is gone and the inbox is shown"));
    m_mail_ptr->deleteFolder(account, QStringLiteral("Bills &- more"));
    QTest::qWait(700);
    check(!has(QStringLiteral("Bills &- more")), QStringLiteral("the outer folder can be deleted now"));

    // Restores what the next step expects: a mail being written
    QMetaObject::invokeMethod(root_ptr, "compose", Q_ARG(QVariant, QVariantMap()));
    QTest::qWait(300);
}

void TestDriver::checkContactTypes()
{
    ContactStore *contacts_ptr = m_mail_ptr->contacts();
    const QString email = QStringLiteral("type@example.net");
    const auto type = [](const ContactStore &store, const QString &address)
    {
        for (int i = 0; i < store.count(); ++i)
        {
            if (store.data(store.index(i), ContactStore::EmailRole).toString() == address)
            {
                return store.data(store.index(i), ContactStore::TypeRole).toInt();
            }
        }

        return -1;
    };
    QQuickWindow *window_ptr = nullptr;

    for (QWindow *candidate_ptr : QGuiApplication::topLevelWindows())
    {
        if (candidate_ptr->isVisible() && candidate_ptr->property("contactType").isValid())
        {
            window_ptr = qobject_cast<QQuickWindow *>(candidate_ptr);
        }
    }

    check(window_ptr != nullptr, QStringLiteral("the contacts window is open"));

    if (window_ptr == nullptr)
    {
        return;
    }

    QQuickItem *box_ptr = findItem(window_ptr->contentItem(), "objectName", QStringLiteral("contactType"));
    check(box_ptr != nullptr && box_ptr->property("count").toInt() == 6
              && box_ptr->property("currentIndex").toInt() == ContactStore::OtherType,
          QStringLiteral("a new contact starts as other"));
    // Saved by the window, as with its button
    QMetaObject::invokeMethod(window_ptr, "edit", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QStringLiteral("Type Test")),
                              Q_ARG(QVariant, email), Q_ARG(QVariant, false), Q_ARG(QVariant, int(ContactStore::ColleagueType)));
    check(box_ptr != nullptr && box_ptr->property("displayText").toString() == QLatin1String("Colleague"),
          QStringLiteral("the box shows the type of the contact"));
    QMetaObject::invokeMethod(window_ptr, "save");
    check(type(*contacts_ptr, email) == ContactStore::ColleagueType, QStringLiteral("the window saves the type"));
    check(box_ptr != nullptr && box_ptr->property("currentIndex").toInt() == ContactStore::OtherType,
          QStringLiteral("the box is reset after saving"));
    // As "Trust sender" and "Add to contacts" do
    contacts_ptr->save(QString(), QStringLiteral("Type Test"), email, true);
    contacts_ptr->save(QString(), QString(), QStringLiteral("plain@example.net"), false);
    Settings settings;
    const ContactStore again(&settings);
    check(type(again, email) == ContactStore::ColleagueType && again.isTrusted(email), QStringLiteral("trusting a contact keeps its type, also after a restart"));
    check(type(again, QStringLiteral("plain@example.net")) == ContactStore::OtherType, QStringLiteral("a contact added without a type is other"));
}

void TestDriver::check(bool ok, const QString &name)
{
    m_failures += ok ? 0 : 1;
    QTextStream(stdout) << (ok ? "PASS " : "FAIL ") << name << Qt::endl;
}

void TestDriver::shot(const QString &name, const QString &title)
{
    const QWindowList windows = QGuiApplication::topLevelWindows();

    for (QWindow *window_ptr : windows)
    {
        QQuickWindow *quick_ptr = qobject_cast<QQuickWindow *>(window_ptr);
        const bool isMain = quick_ptr != nullptr && quick_ptr->property("startAddress").isValid();

        if (quick_ptr != nullptr && quick_ptr->isVisible() && (title.isEmpty() ? isMain : !isMain && quick_ptr->title().startsWith(title)))
        {
            quick_ptr->grabWindow().save(QDir(qEnvironmentVariable("BREEZE_TEST_OUT")).filePath(name + QStringLiteral(".png")));

            return;
        }
    }

    check(false, QStringLiteral("window for ") + name);
}

void TestDriver::next()
{
    QObject *root_ptr = m_qml_ptr->rootObjects().constFirst();
    QQuickItem *content_ptr = qobject_cast<QQuickWindow *>(root_ptr)->contentItem();
    MessageListModel *messages_ptr = m_mail_ptr->messages();
    const QString account = m_mail_ptr->currentAccount();
    QObject *pane_ptr = root_ptr->property("activePane").value<QObject *>();
    const auto row = [messages_ptr](const QString &subject)
    {
        for (int i = 0; i < messages_ptr->count(); ++i)
        {
            if (messages_ptr->get(i).value(QStringLiteral("subject")).toString().contains(subject))
            {
                return i;
            }
        }

        return -1;
    };
    const auto select = [content_ptr](int index)
    {
        QQuickItem *list_ptr = findItem(content_ptr, "objectName", QStringLiteral("messageList"));
        QMetaObject::invokeMethod(list_ptr, "selectRow", Q_ARG(QVariant, index));
    };
    const bool startTls = qEnvironmentVariableIsSet("BREEZE_TEST_STARTTLS");
    QVariantMap values
    {
        { QStringLiteral("name"), QStringLiteral("Žiga Test") }, { QStringLiteral("email"), QStringLiteral("test@example.com") },
        { QStringLiteral("password"), QStringLiteral("wrong") }, { QStringLiteral("savePassword"), true },
        { QStringLiteral("signature"), QStringLiteral("Lep pozdrav\nŽiga") },
        { QStringLiteral("imapHost"), QStringLiteral("localhost") }, { QStringLiteral("imapPort"), startTls ? 21143 : 21993 },
        { QStringLiteral("imapSecurity"), startTls ? 1 : 0 },
        { QStringLiteral("smtpHost"), QStringLiteral("localhost") }, { QStringLiteral("smtpPort"), startTls ? 21587 : 21465 },
        { QStringLiteral("smtpSecurity"), startTls ? 1 : 0 }
    };

    switch (m_step++)
    {
    case 0:
        shot(QStringLiteral("01-empty"));
        QMetaObject::invokeMethod(root_ptr, "openAccount", Q_ARG(QVariant, QString()));

        if (qEnvironmentVariableIsSet("BREEZE_TEST_ONLINE"))
        {
            checkOnline();
        }

        break;

    case 1:
        shot(QStringLiteral("02-account"), QStringLiteral("Add account"));
        checkProvidersAndStart();

        for (QWindow *window_ptr : QGuiApplication::allWindows())
        {
            if (window_ptr->title() == QLatin1String("Add account"))
            {
                for (const QString &id : { QStringLiteral("gmail"), QStringLiteral("outlook") })
                {
                    QMetaObject::invokeMethod(window_ptr, "chooseProvider", Q_ARG(QVariant, id));
                    QCoreApplication::processEvents();
                    shot(QStringLiteral("02-account-") + id, QStringLiteral("Add account"));
                }
            }
        }

        check(m_mail_ptr->saveAccount(values).isEmpty(), QStringLiteral("account is saved"));
        break;

    case 2:
        check(m_passwords.size() == 1 && m_passwords.constFirst().contains(QStringLiteral("Signing in failed")), QStringLiteral("wrong password is refused"));
        shot(QStringLiteral("03-password"));
        m_mail_ptr->providePassword(m_mail_ptr->accounts().constFirst().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("pass \"wörd"), true);

        for (QObject *object_ptr : content_ptr->window()->findChildren<QObject *>())
        {
            if (QString::fromLatin1(object_ptr->metaObject()->className()).startsWith(QLatin1String("PasswordDialog")))
            {
                QMetaObject::invokeMethod(object_ptr, "close");
            }
        }

        break;

    case 3:
        check(m_mail_ptr->online(), QStringLiteral("signed in"));
        check(messages_ptr->count() == 50 && m_mail_ptr->total() > 50, QStringLiteral("newest mails are listed"));
        check(m_mail_ptr->securityInfo(account).value(QStringLiteral("protocol")).toString().startsWith(QLatin1String("TLS 1.")), QStringLiteral("connection is encrypted"));
        checkLabels();

        if (qEnvironmentVariableIsSet("BREEZE_TEST_MODEL"))
        {
            checkLocalModel();
        }

        m_mail_ptr->loadMore();
        select(row(QStringLiteral("Newsletter")));
        break;

    case 4:
        check(messages_ptr->count() == m_mail_ptr->total(), QStringLiteral("older mails are added"));
        check(pane_ptr->property("uid").toInt() > 0, QStringLiteral("mail is shown"));
        check(messages_ptr->get(row(QStringLiteral("Newsletter"))).value(QStringLiteral("seen")).toBool(), QStringLiteral("mail is marked as read"));
        shot(QStringLiteral("04-html"));
        checkAttachment(pane_ptr);
        m_mail_ptr->settings()->setDarkMode(true);
        select(row(QStringLiteral("Račun")));
        break;

    case 5:
        shot(QStringLiteral("05-dark-plain"));
        m_mail_ptr->settings()->setDarkMode(false);

        for (const MessageView *view_ptr : root_ptr->findChildren<MessageView *>())
        {
            if (view_ptr->loaded() && view_ptr->subject() == QStringLiteral("Račun"))
            {
                const QVariantMap plain = view_ptr->answer(QStringLiteral("forward"));
                const QVariantMap original = view_ptr->answer(QStringLiteral("forwardOriginal"));
                const QString body = original.value(QStringLiteral("body")).toString();
                check(plain.value(QStringLiteral("subject")).toString() == QStringLiteral("Fwd: Račun")
                          && plain.value(QStringLiteral("body")).toString().contains(QStringLiteral("ana@")), QStringLiteral("forward names the sender"));
                check(original.value(QStringLiteral("subject")).toString() == QStringLiteral("Račun") && !body.isEmpty()
                          && !body.contains(QStringLiteral("ana@")) && !body.contains(QStringLiteral("----"))
                          && plain.value(QStringLiteral("body")).toString().endsWith(body) && !original.contains(QStringLiteral("inReplyTo")),
                      QStringLiteral("forward original looks like a new mail"));
                m_count = -1;
            }
        }

        check(m_count == -1, QStringLiteral("forwarding was checked"));
        checkWriting();
        break;

    case 6:
        shot(QStringLiteral("06-reply"));
        QMetaObject::invokeMethod(root_ptr->property("currentPage").value<QObject *>(), "send");
        break;

    case 7:
        check(m_sent == QStringList { QStringLiteral("ok") }, QStringLiteral("reply is sent: ") + m_sent.join(QLatin1Char('|')));
        check(messages_ptr->get(row(QStringLiteral("Račun"))).value(QStringLiteral("answered")).toBool(), QStringLiteral("mail is marked as answered"));
        check(root_ptr->property("currentPage").isNull() || root_ptr->property("currentPage").value<QObject *>() == nullptr, QStringLiteral("compose tab is closed"));
        m_mail_ptr->send(QStringLiteral("x"), { { QStringLiteral("account"), account }, { QStringLiteral("to"), QStringLiteral("refused@example.com") } });
        m_mail_ptr->search(QStringLiteral("račun"));
        break;

    case 8:
        check(m_sent.size() == 2 && m_sent.constLast().contains(QStringLiteral("refused")), QStringLiteral("refused recipient is reported"));
        check(messages_ptr->count() == 1, QStringLiteral("search finds the mail"));
        m_mail_ptr->selectFolder(account, QStringLiteral("Sent"));
        break;

    case 9:
        check(messages_ptr->count() == 1 && messages_ptr->get(0).value(QStringLiteral("subject")).toString().startsWith(QLatin1String("Re: ")), QStringLiteral("copy is in the sent folder"));
        m_mail_ptr->selectFolder(account, QStringLiteral("INBOX"));
        break;

    case 10:
    {
        const int index = row(QStringLiteral("Mail 44"));
        const quint32 uid = messages_ptr->get(index).value(QStringLiteral("uid")).toUInt();
        QMetaObject::invokeMethod(root_ptr, "openMessageTab", Q_ARG(QVariant, account), Q_ARG(QVariant, QStringLiteral("INBOX")),
                                  Q_ARG(QVariant, uid), Q_ARG(QVariant, QStringLiteral("Mail 44")));
        m_mail_ptr->setFlagged(account, QStringLiteral("INBOX"), uid, true);
        QMetaObject::invokeMethod(root_ptr, "compose", Q_ARG(QVariant, QVariantMap()));
        break;
    }

    case 11:
        shot(QStringLiteral("07-tabs"));
        QMetaObject::invokeMethod(root_ptr, "removeTab", Q_ARG(QVariant, root_ptr->property("nextTab").toInt() - 1));
        m_mail_ptr->removeMessage(account, QStringLiteral("INBOX"), messages_ptr->get(row(QStringLiteral("Mail 44"))).value(QStringLiteral("uid")).toUInt());
        break;

    case 12:
        check(row(QStringLiteral("Mail 44")) < 0, QStringLiteral("deleted mail is gone"));
        check(root_ptr->property("currentPage").value<QObject *>() == nullptr, QStringLiteral("its tab is closed"));
        m_mail_ptr->selectFolder(account, QStringLiteral("Trash"));
        QMetaObject::invokeMethod(root_ptr, "openLink", Q_ARG(QVariant, QStringLiteral("http://user@www.example.com/page?utm_source=x")));
        break;

    case 13:
        check(messages_ptr->count() == 1, QStringLiteral("deleted mail is in the trash"));
        shot(QStringLiteral("08-link"));
        QMetaObject::invokeMethod(root_ptr, "openSettings");
        QMetaObject::invokeMethod(root_ptr, "openHelp");
        QMetaObject::invokeMethod(root_ptr, "openAbout");
        QMetaObject::invokeMethod(root_ptr, "openContacts");
        checkContactTypes();
        QMetaObject::invokeMethod(root_ptr, "openExit");
        break;

    case 14:
        shot(QStringLiteral("09-settings"), QStringLiteral("Settings"));
        shot(QStringLiteral("10-help"), QStringLiteral("BreezeMail Help"));
        shot(QStringLiteral("11-about"), QStringLiteral("BreezeMail - Private Email Client v"));
        shot(QStringLiteral("12-contacts"), QStringLiteral("Contacts"));
        m_mail_ptr->contacts()->remove(QStringLiteral("type@example.net"));
        m_mail_ptr->contacts()->remove(QStringLiteral("plain@example.net"));
        shot(QStringLiteral("13-exit"), QStringLiteral("Exit"));
        QMetaObject::invokeMethod(root_ptr, "showCertificate", Q_ARG(QVariant, account));
        break;

    case 15:
        shot(QStringLiteral("14-certificate"));
        m_mail_ptr->burn();
        break;

    case 16:
        check(!m_mail_ptr->online() && messages_ptr->count() == 0, QStringLiteral("burn signs out and empties the list"));
        check(!m_viewed.isEmpty() && !QFile::exists(m_viewed), QStringLiteral("burn deletes the opened attachment"));
        shot(QStringLiteral("15-burned"));
        // The saved password signs in again, this time with TLS 1.3 only
        m_mail_ptr->settings()->setStrictTls13(true);
        m_mail_ptr->start();
        break;

    case 17:
        check(m_mail_ptr->online() && m_mail_ptr->securityInfo(m_mail_ptr->currentAccount()).value(QStringLiteral("protocol")).toString() == QLatin1String("TLS 1.3"),
              QStringLiteral("saved password signs in again with TLS 1.3"));
        // The second account signs in with the browser
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "browse");
        values = { { QStringLiteral("name"), QStringLiteral("Web") }, { QStringLiteral("email"), QStringLiteral("test@web.test") },
                   { QStringLiteral("savePassword"), true }, { QStringLiteral("imapHost"), QStringLiteral("127.0.0.1") }, { QStringLiteral("imapPort"), 21993 },
                   { QStringLiteral("smtpHost"), QStringLiteral("127.0.0.1") }, { QStringLiteral("smtpPort"), 21465 } };
        check(m_mail_ptr->saveAccount(values).isEmpty(), QStringLiteral("account with browser sign-in is saved"));
        break;

    case 18:
    {
        const QString web = m_mail_ptr->accounts().constLast().toMap().value(QStringLiteral("id")).toString();
        // The answers can arrive in another order
        m_pages.sort();
        check(m_pages == QStringList { QStringLiteral("200"), QStringLiteral("404"), QStringLiteral("404") },
              QStringLiteral("only the right answer of the browser counts: ") + m_pages.join(QLatin1Char(' ')));
        check(!m_mail_ptr->securityInfo(web).isEmpty() && m_passwords.size() == 1, QStringLiteral("signed in with a renewed access token"));
        m_sent.clear();
        const QString error = m_mail_ptr->send(QStringLiteral("w"), { { QStringLiteral("account"), web }, { QStringLiteral("to"), QStringLiteral("a@example.com") } });
        check(error.isEmpty(), QStringLiteral("mail is accepted ") + error);
        break;
    }

    case 19:
        check(m_sent == QStringList { QStringLiteral("ok") }, QStringLiteral("mail is sent with the access token: ") + m_sent.join(QLatin1Char('|')));
        // The saved refresh token is refused this time
        m_mail_ptr->burn();
        m_mail_ptr->start();
        break;

    case 20:
        check(m_passwords.size() == 2 && m_passwords.constLast().contains(QStringLiteral("grant has expired")) && !m_passwords.constLast().contains(QStringLiteral("Trace")),
              QStringLiteral("expired sign-in is asked for again: ") + m_passwords.constLast());
        shot(QStringLiteral("16-web"));
        break;

    case 21:
        // Real keys and clicks need the main window alone on the screen
        for (QObject *object_ptr : content_ptr->window()->findChildren<QObject *>())
        {
            if (object_ptr->property("opened").toBool())
            {
                QMetaObject::invokeMethod(object_ptr, "close");
            }
        }

        for (QWindow *window_ptr : QGuiApplication::allWindows())
        {
            if (window_ptr != root_ptr && window_ptr->isVisible() && !window_ptr->title().isEmpty())
            {
                window_ptr->close();
            }
        }

        content_ptr->window()->requestActivate();
        m_mail_ptr->selectFolder(account, QStringLiteral("INBOX"));
        break;

    case 22:
    {
        QObject *list_ptr = root_ptr->findChild<QObject *>(QStringLiteral("messageList"));
        QQuickItem *item_ptr = qobject_cast<QQuickItem *>(list_ptr);
        QWindow *window_ptr = content_ptr->window();
        const auto click = [item_ptr, window_ptr](int line, Qt::KeyboardModifiers modifiers)
        {
            QTest::mouseClick(window_ptr, Qt::LeftButton, modifiers, item_ptr->mapToScene(QPointF(150, line * 64 + 30)).toPoint());
            QTest::qWait(60);
        };
        const auto selected = [list_ptr]()
        {
            return list_ptr->property("selectedCount").toInt();
        };
        const auto flagged = [messages_ptr](int line)
        {
            return messages_ptr->get(line).value(QStringLiteral("flagged")).toBool();
        };
        click(0, Qt::NoModifier);
        QTest::qWait(500);
        QTest::keyClick(window_ptr, Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
        check(flagged(0) && pane_ptr->property("flagged").toBool(), QStringLiteral("Ctrl+Shift+G flags the mail"));
        shot(QStringLiteral("17-flagged"));
        QTest::keyClick(window_ptr, Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
        check(!flagged(0) && !pane_ptr->property("flagged").toBool(), QStringLiteral("and removes the flag"));
        QTest::keyClick(window_ptr, Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
        click(1, Qt::NoModifier);
        check(!pane_ptr->property("flagged").toBool(), QStringLiteral("the next mail is not flagged"));
        check(selected() == 0 && list_ptr->property("currentUid").toInt() > 0, QStringLiteral("click selects one mail"));
        click(3, Qt::ControlModifier);
        check(selected() == 2, QStringLiteral("Ctrl and click adds a mail"));
        click(6, Qt::ShiftModifier);
        check(selected() == 4, QStringLiteral("Shift and click selects a range"));
        QTest::keyClick(window_ptr, Qt::Key_Down, Qt::ShiftModifier);
        check(selected() == 5, QStringLiteral("Shift and Down extends it"));
        QTest::keyClick(window_ptr, Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
        check(!flagged(2) && flagged(3) && flagged(7) && !flagged(8), QStringLiteral("the selected mails are flagged"));
        shot(QStringLiteral("17-selected"));
        QTest::keyClick(window_ptr, Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
        check(flagged(0) && !flagged(3) && !flagged(7), QStringLiteral("and their flags are removed"));

        const auto unread = [messages_ptr]()
        {
            int result = 0;

            for (int line = 3; line <= 7; ++line)
            {
                result += !messages_ptr->get(line).value(QStringLiteral("seen")).toBool();
            }

            return result;
        };
        const int before = unread();
        const int all = m_mail_ptr->unread();
        const bool next = messages_ptr->get(8).value(QStringLiteral("seen")).toBool();
        // Entries of the open menu that belong to several mails
        const auto entries = [window_ptr, item_ptr]()
        {
            QTest::mouseClick(window_ptr, Qt::RightButton, Qt::NoModifier, item_ptr->mapToScene(QPointF(150, 5 * 64 + 30)).toPoint());
            QTest::qWait(400);
            QList<QQuickItem *> result;

            for (const QString &text : { QStringLiteral("Open 5 mails in tabs"), QStringLiteral("Mark 5 mails as unread"), QStringLiteral("Mark 5 mails as read") })
            {
                QQuickItem *entry_ptr = findItem(qobject_cast<QQuickWindow *>(window_ptr)->contentItem(), "text", text);
                result.append(entry_ptr != nullptr && entry_ptr->isVisible() && entry_ptr->isEnabled() ? entry_ptr : nullptr);
            }

            return result;
        };
        const auto press = [window_ptr](QQuickItem *entry_ptr)
        {
            if (entry_ptr != nullptr)
            {
                QTest::mouseClick(window_ptr, Qt::LeftButton, Qt::NoModifier, entry_ptr->mapToScene(QPointF(20, entry_ptr->height() / 2)).toPoint());
                QTest::qWait(400);
            }
        };
        QMetaObject::invokeMethod(list_ptr, "markSelected", Q_ARG(QVariant, true));
        check(unread() == 0 && m_mail_ptr->unread() == all - before, QStringLiteral("the selected mails are read, unread before: %1").arg(before));
        QList<QQuickItem *> menu = entries();
        check(menu.at(0) != nullptr && menu.at(1) != nullptr && menu.at(2) == nullptr && selected() == 5, QStringLiteral("the menu can open them or mark them as unread"));
        press(menu.at(1));
        check(unread() == 5 && m_mail_ptr->unread() == all - before + 5 && selected() == 5, QStringLiteral("five mails are marked as unread"));
        check(messages_ptr->get(8).value(QStringLiteral("seen")).toBool() == next, QStringLiteral("the next mail is not"));
        m_mail_ptr->setSeen(account, QStringLiteral("INBOX"), messages_ptr->get(4).value(QStringLiteral("uid")).toUInt(), true);
        menu = entries();
        check(menu.at(1) != nullptr && menu.at(2) != nullptr, QStringLiteral("read and unread mails can be marked both ways"));
        shot(QStringLiteral("17-menu"));
        Settings *settings_ptr = m_mail_ptr->settings();
        QStringList narrow;

        for (const QString &code : settings_ptr->languageCodes())
        {
            settings_ptr->setLanguage(code);
            QTest::qWait(50);

            for (const QQuickItem *entry_ptr : std::as_const(menu))
            {
                if (entry_ptr != nullptr && entry_ptr->width() < entry_ptr->implicitWidth())
                {
                    narrow.append(code + QLatin1Char(' ') + entry_ptr->property("text").toString());
                }
            }

            if (code == QLatin1String("bg"))
            {
                shot(QStringLiteral("17-menu-bg"));
            }
        }

        settings_ptr->setLanguage(QStringLiteral("en"));
        QTest::qWait(50);
        check(narrow.isEmpty(), QStringLiteral("the menu is wide enough in all languages: ") + narrow.join(QStringLiteral(" | ")));
        press(menu.at(0));
        QTest::qWaitFor([&unread]() { return unread() == 0; }, 5000);
        QObject *page_ptr = qvariant_cast<QObject *>(root_ptr->property("currentPage"));
        check(page_ptr != nullptr && page_ptr->property("uid").toUInt() == messages_ptr->get(3).value(QStringLiteral("uid")).toUInt(),
              QStringLiteral("the first of the opened mails is shown"));
        check(unread() == 0 && m_mail_ptr->unread() == all - before, QStringLiteral("all five are open and read"));
        shot(QStringLiteral("17-tabs"));
        const int firstTab = root_ptr->property("nextTab").toInt() - 5;

        for (int number = firstTab; number < firstTab + 5; ++number)
        {
            QMetaObject::invokeMethod(root_ptr, "removeTab", Q_ARG(QVariant, number));
        }

        QTest::qWait(200);
        check(root_ptr->property("activePane").value<QObject *>() == pane_ptr && selected() == 5, QStringLiteral("five tabs were opened, the mails are still selected"));
        item_ptr->forceActiveFocus();
        m_count = m_mail_ptr->total();
        QTest::keyClick(window_ptr, Qt::Key_Delete);
        check(m_mail_ptr->total() == m_count - 5 && selected() == 0, QStringLiteral("Delete removes the selected mails"));
        break;
    }

    case 23:
    {
        QObject *list_ptr = root_ptr->findChild<QObject *>(QStringLiteral("messageList"));
        check(m_mail_ptr->total() == m_count - 5 && messages_ptr->count() == 50, QStringLiteral("older mails fill the list up"));
        // This list was read from the server again
        check(messages_ptr->get(0).value(QStringLiteral("flagged")).toBool() && !messages_ptr->get(1).value(QStringLiteral("flagged")).toBool(),
              QStringLiteral("the server keeps the flag"));
        checkArrivals();
        const int unread = m_mail_ptr->unread();
        m_count = m_mail_ptr->total();
        QTest::keyClick(content_ptr->window(), Qt::Key_A, Qt::ControlModifier);
        check(list_ptr->property("selectedCount").toInt() == 50, QStringLiteral("Ctrl+A selects all mails of the list"));
        shot(QStringLiteral("18-all"));
        QTest::keyClick(content_ptr->window(), Qt::Key_Delete);
        check(m_mail_ptr->total() == m_count - 50, QStringLiteral("and Delete removes them, unread before: %1").arg(unread));
        break;
    }

    case 24:
        check(messages_ptr->count() == m_mail_ptr->total() && messages_ptr->count() > 0, QStringLiteral("the rest is shown: %1").arg(messages_ptr->count()));
        check(m_mail_ptr->unread() == 0, QStringLiteral("no unread mail is left"));

        for (int count : { 0, 1, 12, 250 })
        {
            const QIcon icon = TrayController::numberedIcon(count);
            icon.pixmap(QSize(16, 16), 1.0).save(qEnvironmentVariable("BREEZE_TEST_OUT") + QStringLiteral("/tray-%1-16.png").arg(count));
            icon.pixmap(QSize(32, 32), 1.0).save(qEnvironmentVariable("BREEZE_TEST_OUT") + QStringLiteral("/tray-%1-32.png").arg(count));
        }
        break;

    case 25:
        // A mail to oneself is a new mail
        m_mail_ptr->send(QStringLiteral("self"), { { QStringLiteral("account"), account }, { QStringLiteral("to"), QStringLiteral("test@example.com") } });
        // Announced as soon as the server reports it, at the latest by the check
        QTest::qWaitFor([this]() { return m_sent.contains(QStringLiteral("ok")) && toastVisible(); }, 1500);

        if (!toastVisible())
        {
            m_mail_ptr->refresh();
            QTest::qWaitFor([this]() { return toastVisible(); }, 3000);
        }

        QTest::qWait(700);
        check(m_mail_ptr->unread() == 1, QStringLiteral("the new mail is counted"));
        check(toastVisible(), QStringLiteral("new mail is announced"));
        shot(QStringLiteral("19-toast"), QStringLiteral("New mail"));
        QTest::qWait(700);
        check(toastVisible(), QStringLiteral("still after 1.4 seconds"));
        QTest::qWait(1000);
        check(!toastVisible(), QStringLiteral("but not after 2.4 seconds"));
        m_mail_ptr->selectFolder(account, QStringLiteral("Trash"));
        break;

    case 26:
        QTest::keyClick(content_ptr->window(), Qt::Key_A, Qt::ControlModifier);
        m_count = m_mail_ptr->total();
        QTest::keyClick(content_ptr->window(), Qt::Key_Delete);
        QTest::qWait(300);
        check(m_mail_ptr->total() == m_count, QStringLiteral("deleting for good asks first"));
        shot(QStringLiteral("20-ask"));
        QTest::keyClick(content_ptr->window(), Qt::Key_Escape);
        QTest::qWait(400);
        QMetaObject::invokeMethod(root_ptr, "compose", Q_ARG(QVariant, QVariantMap()));
        break;

    case 27:
    {
        const auto press = [this, content_ptr](const QString &text)
        {
            QQuickItem *button_ptr = findItem(content_ptr->window()->contentItem(), "text", text);
            check(button_ptr != nullptr, QStringLiteral("button ") + text);

            if (button_ptr != nullptr)
            {
                QMetaObject::invokeMethod(button_ptr, "clicked");
            }

            QTest::qWait(1200);
        };
        press(QStringLiteral("Scan"));
        shot(QStringLiteral("21-scan"));
        QObject *dialog_ptr = root_ptr->property("currentPage").value<QObject *>()->findChild<QObject *>(QStringLiteral("scanDialog"));
        check(dialog_ptr != nullptr && dialog_ptr->property("opened").toBool(), QStringLiteral("scan dialog is open"));

        if (dialog_ptr == nullptr)
        {
            break;
        }

        QMetaObject::invokeMethod(dialog_ptr, "scan");
        QTest::qWait(1200);
        check(dialog_ptr->property("pageCount").toInt() == 1, QStringLiteral("a page is scanned"));
        press(QStringLiteral("Scan more"));
        check(dialog_ptr->property("pageCount").toInt() == 2, QStringLiteral("a second page is added"));
        shot(QStringLiteral("22-scanned"));
        QMetaObject::invokeMethod(dialog_ptr, "attachRequested");
        QTest::qWait(500);
        check(!dialog_ptr->property("visible").toBool() && dialog_ptr->property("pageCount").toInt() == 0, QStringLiteral("the dialog closes and forgets the pages"));
        check(findItem(content_ptr, "name", QStringLiteral("Scan.pdf")) != nullptr, QStringLiteral("the scan is attached"));
        shot(QStringLiteral("23-attached"));

        if (qEnvironmentVariableIsSet("BREEZE_TEST_SCANNER"))
        {
            checkScanner();
        }

        break;
    }

    case 28:
        checkFolders();
        break;

    case 29:
        checkLanguages();
        break;

    default:
        QTextStream(stdout) << (m_failures == 0 ? "ALL PASSED" : "FAILED") << Qt::endl;
        QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\BreezeMailTest"), QSettings::NativeFormat).clear();
        QCoreApplication::exit(m_failures);

        return;
    }

    QTimer::singleShot(STEP_MS, this, &TestDriver::next);
}
