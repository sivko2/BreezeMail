#include "DraftPrompt.h"
#include "HtmlSanitizer.h"
#include "ImapParser.h"
#include "LabelPrompt.h"
#include "Mime.h"
#include "ScanDocument.h"

#include <QAbstractTextDocumentLayout>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QTextDocument>
#include <QtTest>

// Tests of everything that reads data from strangers
class TestMail : public QObject
{
    Q_OBJECT

private slots:
    /* Encoded words of all kinds. */
    void decodesHeaders()
    {
        QCOMPARE(Mime::decodeHeader("=?UTF-8?Q?Ob=C4=8Dina_=C5=A0kofja?= Loka"), QStringLiteral("Občina Škofja Loka"));
        QCOMPARE(Mime::decodeHeader("=?iso-8859-2?B?6OnoIA==?="), QStringLiteral("čéč"));
        // A character split over two words
        QCOMPARE(Mime::decodeHeader("=?utf-8?B?xA==?= =?utf-8?B?jQ==?="), QStringLiteral("č"));
        QCOMPARE(Mime::decodeHeader("a\r\nBcc: x"), QStringLiteral("a  Bcc: x"));
        QCOMPARE(Mime::decodeHeader("=?bad"), QStringLiteral("=?bad"));
    }

    /* Address lists, also hostile ones. */
    void parsesAddresses()
    {
        auto list = Mime::parseAddresses(QStringLiteral("\"Novak, Ana\" <ana@example.si>, bor@example.si (Bor); Undisclosed:;"));
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0].name, QStringLiteral("Novak, Ana"));
        QCOMPARE(list[0].email, QStringLiteral("ana@example.si"));
        QCOMPARE(list[1].email, QStringLiteral("bor@example.si"));
        // An encoded name must not turn into another address
        list = Mime::parseAddresses(QStringLiteral("=?utf-8?Q?boss=40bank.com=3E=2C?= <evil@example.com>"));
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].email, QStringLiteral("evil@example.com"));
        // Text written by joinAddresses is read back
        const auto again = Mime::parseAddresses(Mime::joinAddresses({ { QStringLiteral("A \"B\", C"), QStringLiteral("a@b.c") } }));
        QCOMPARE(again.size(), 1);
        QCOMPARE(again[0].name, QStringLiteral("A \"B\", C"));
    }

    /* Addresses for SMTP commands. */
    void validatesAddresses()
    {
        QVERIFY(Mime::isValidAddress(QStringLiteral("ana.novak+x@example.si")));
        QVERIFY(!Mime::isValidAddress(QStringLiteral("ana")));
        QVERIFY(!Mime::isValidAddress(QStringLiteral("a@b>\r\nRCPT TO:<c@d")));
        QVERIFY(!Mime::isValidAddress(QStringLiteral("a@b.c\n")));
    }

    /* Nested containers, encodings and attachments. */
    void parsesMultipart()
    {
        const QByteArray raw =
            "From: Ana <ana@example.si>\r\nSubject: Test\r\nDate: Thu, 24 Dec 2026 10:00:00 GMT\r\n"
            "Content-Type: multipart/mixed; boundary=\"x\"\r\n\r\npreamble\r\n"
            "--x\r\nContent-Type: multipart/alternative; boundary=xx\r\n\r\n"
            "--xx\r\nContent-Type: text/plain; charset=windows-1250\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n=E8a=\r\nj\r\n"
            "--xx\r\nContent-Type: text/html; charset=utf-8\r\n\r\n<b>caj</b><img src=\"cid:p1\">\r\n--xx--\r\n"
            "--x\r\nContent-Type: image/png\r\nContent-ID: <p1>\r\nContent-Transfer-Encoding: base64\r\n\r\nAAAA\r\n"
            "--x\r\nContent-Type: application/pdf\r\nContent-Disposition: attachment; filename*0*=utf-8''ra%C4%8D; filename*1=un.pdf\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\nSGVsbG8=\r\n--x--\r\nepilogue";
        const MailMessage mail = Mime::parse(raw);
        QCOMPARE(mail.text.trimmed(), QStringLiteral("čaj"));
        QVERIFY(mail.html.startsWith(QStringLiteral("<b>caj</b>")));
        QCOMPARE(mail.date.toUTC().toString(Qt::ISODate), QStringLiteral("2026-12-24T10:00:00Z"));
        QCOMPARE(mail.attachments.size(), 2);
        QVERIFY(mail.attachments[0].embedded);
        QVERIFY(!mail.attachments[1].embedded);
        QCOMPARE(mail.attachments[1].name, QStringLiteral("račun.pdf"));
        QCOMPARE(mail.attachments[1].data, QByteArray("Hello"));
        QVERIFY(mail.mixed);
    }

    /* Endless nesting and cut off mails must end. */
    void survivesBrokenMails()
    {
        QByteArray nested;

        for (int i = 0; i < 2000; ++i)
        {
            const QByteArray name = "b" + QByteArray::number(i);
            nested += "Content-Type: multipart/mixed; boundary=" + name + "\r\n\r\n--" + name + "\r\n";
        }

        Mime::parse(nested);
        Mime::parse(QByteArray());
        Mime::parse("\r\n");
        Mime::parse("Content-Type: multipart/mixed\r\n\r\nx");
        QCOMPARE(Mime::parse("Subject: a\n\nbody").text, QStringLiteral("body"));
    }

    /* Built mails are read back and leak nothing. */
    void buildsMails()
    {
        OutgoingMail mail;
        mail.from = { QStringLiteral("Žiga Čuk"), QStringLiteral("ziga@example.si") };
        mail.to = { { QStringLiteral("Ana\r\nBcc: evil@example.com"), QStringLiteral("ana@example.si") } };
        mail.subject = QStringLiteral("Zelo dolga zadeva s šumniki, ki se mora pravilno razdeliti na več vrstic \u2013 ččč šššš žžžžž\r\nX-Evil: 1");
        mail.text = QStringLiteral("Živjo\n.pika\nkonec");
        MailAttachment attachment;
        attachment.name = QStringLiteral("poročilo.txt");
        attachment.mimeType = QStringLiteral("text/plain");
        attachment.data = QByteArray(5000, 'x');
        mail.attachments = { attachment };
        const QByteArray raw = Mime::build(mail);

        QVERIFY(!raw.contains("\r\nBcc:"));
        QVERIFY(!raw.contains("\r\nX-Evil"));
        QVERIFY(!raw.contains("User-Agent"));
        QVERIFY(raw.contains(" +0000\r\n"));
        QVERIFY(!QByteArray(raw).replace("\r\n", "").contains('\n'));

        for (const QByteArray &line : raw.split('\n'))
        {
            QVERIFY(line.size() <= 998);
        }

        const MailMessage read = Mime::parse(raw);
        QCOMPARE(read.from[0].name, mail.from.name);
        QVERIFY(read.subject.startsWith(QStringLiteral("Zelo dolga zadeva s šumniki")));
        QVERIFY(read.subject.contains(QStringLiteral("žžžžž")));
        QCOMPARE(read.text.trimmed(), mail.text);
        QCOMPARE(read.attachments.size(), 1);
        QCOMPARE(read.attachments[0].name, attachment.name);
        QCOMPARE(read.attachments[0].data, attachment.data);
    }

    /* File names given by senders. */
    void cleansFileNames()
    {
        QCOMPARE(Mime::safeFileName(QStringLiteral("..\\..\\Startup\\a.exe")), QStringLiteral("a.exe"));
        QCOMPARE(Mime::safeFileName(QStringLiteral("/etc/passwd")), QStringLiteral("passwd"));
        QCOMPARE(Mime::safeFileName(QStringLiteral("a:b.txt. ")), QStringLiteral("a_b.txt"));
        QCOMPARE(Mime::safeFileName(QStringLiteral("CON.txt")), QStringLiteral("_CON.txt"));
        QCOMPARE(Mime::safeFileName(QStringLiteral("..")), QStringLiteral("attachment"));
        // "fdp.exe" disguised as "exe.pdf"
        QCOMPARE(Mime::safeFileName(QStringLiteral("a\u202Efdp.exe")), QStringLiteral("afdp.exe"));
    }

    /* Only documents, pictures and videos may be opened with another program. */
    void limitsOpenedFiles()
    {
        for (const char *name_ptr : { "a.pdf", "a.DOCX", "a.pptx", "a.xlsx", "a.jpg", "a.JPEG", "a.png", "a.gif", "a.mp4", "a.avi", "b.exe.mkv" })
        {
            QVERIFY2(Mime::isViewable(QString::fromLatin1(name_ptr)), name_ptr);
        }

        for (const char *name_ptr : { "a.pdf.exe", "a.docm", "a.doc", "a.html", "a.svg", "a.lnk", "a.zip", "pdf", ".pdf", "a.", "", "a.pdf ", "a.pdf:x.exe" })
        {
            QVERIFY2(!Mime::isViewable(QString::fromLatin1(name_ptr)), name_ptr);
        }
    }

    /* Nothing active and no address may get through. */
    void removesActiveContent_data()
    {
        QTest::addColumn<QString>("html");
        QTest::newRow("script") << QStringLiteral("<script>fetch('https://evil.example')</script>ok");
        QTest::newRow("style element") << QStringLiteral("<style>@import url(https://evil.example)</style>ok");
        QTest::newRow("link") << QStringLiteral("<link rel=stylesheet href='https://evil.example/a.css'>ok");
        QTest::newRow("css url") << QStringLiteral("<div style=\"background-image:url(https://evil.example/a.png)\">ok</div>");
        QTest::newRow("css url short") << QStringLiteral("<div style='background:url(//evil.example/a)'>ok</div>");
        QTest::newRow("css escape") << QStringLiteral("<div style='background-color:u\\72l(//evil.example/a)'>ok</div>");
        QTest::newRow("background") << QStringLiteral("<table background='https://evil.example/a.png'><tr><td>ok</td></tr></table>");
        QTest::newRow("iframe") << QStringLiteral("<iframe src='https://evil.example'></iframe>ok");
        QTest::newRow("file image") << QStringLiteral("<img src='file://evil.example/share/a.png'>ok");
        QTest::newRow("unc image") << QStringLiteral("<img src='\\\\evil.example\\share\\a.png'>ok");
        QTest::newRow("qrc image") << QStringLiteral("<img src='image://mail/evil.example'>ok");
        QTest::newRow("javascript link") << QStringLiteral("<a href='java&#115;cript:evil.example'>ok</a>");
        QTest::newRow("event") << QStringLiteral("<b onclick='evil.example'>ok</b>");
        QTest::newRow("comment") << QStringLiteral("<!-- <img src='https://evil.example'> -->ok");
        QTest::newRow("quote trick") << QStringLiteral("<font color='red\" x=\"evil.example'>ok</font>");
        QTest::newRow("hidden") << QStringLiteral("<div style='display:none'>evil.example<div>x</div></div>ok");
        QTest::newRow("svg") << QStringLiteral("<svg><image href='https://evil.example/a'/></svg>ok");
    }

    void removesActiveContent()
    {
        QFETCH(QString, html);
        const QString clean = HtmlSanitizer::sanitize(html, SanitizerOptions()).html;
        QVERIFY2(!clean.contains(QStringLiteral("evil.example")), qPrintable(clean));
        QVERIFY2(clean.contains(QStringLiteral("ok")), qPrintable(clean));
    }

    /* Remote pictures wait, trackers vanish, embedded ones are shown. */
    void handlesImages()
    {
        SanitizerOptions options;
        options.isTracker = [](const QString &host)
        {
            return host == QLatin1String("track.example");
        };
        options.embeddedImage = [](const QString &source)
        {
            return source == QLatin1String("cid:a") ? QStringLiteral("image://mail/1") : QString();
        };
        const SanitizedHtml clean = HtmlSanitizer::sanitize(QStringLiteral(
            "<img src=http://pics.example/a.png alt=Logo><img src='https://x.example/p' width=1 height=1>"
            "<img src='https://y.example/p' style='width:1px;height:1px'><img src=https://track.example/b.png><img src='cid:a' width=20>"), options);
        QCOMPARE(clean.remoteImages, QStringList { QStringLiteral("https://pics.example/a.png") });
        QCOMPARE(clean.trackers, 3);
        QVERIFY(clean.html.contains(QStringLiteral("[Logo]")));
        QVERIFY(clean.html.contains(QStringLiteral("<img src=\"image://mail/1\" width=\"20\">")));
        QVERIFY(!clean.html.contains(QStringLiteral("https://")));
    }

    /* Qt needs twice the time for every table around a table: newsletters must not block BreezeMail. */
    void flattensTables()
    {
        const auto clean = [](const QString &html)
        {
            return HtmlSanitizer::sanitize(html, SanitizerOptions()).html;
        };
        const QString columns = QStringLiteral("<table><tr><td>left</td><td>right</td></tr></table>");
        const QString wrapper = QStringLiteral("<table width='100%' bgcolor='#000080'><tr style='color:#ffffff'><td align='center'>%1</td></tr></table>");
        QCOMPARE(clean(columns), columns);
        // A table around another one becomes a block
        QCOMPARE(clean(QStringLiteral("<table><tr style='color:#ffffff'><td align='center'>%1</td></tr></table>").arg(columns)),
                 QStringLiteral("<div><div style=\"color:#ffffff;text-align:center;\">") + columns + QStringLiteral("</div></div>"));
        // It hands its background down when it cannot stay: white text must not end on white paper
        const QString coloured = QStringLiteral("<table bgcolor=\"%1\"><tr><td>%2</td></tr></table>");
        const QString deep = clean(coloured.arg(QStringLiteral("#ffffff"), coloured.arg(QStringLiteral("#eeeeee"), coloured.arg(QStringLiteral("#000080"), columns))));
        QVERIFY2(deep.contains(QStringLiteral("<table style=\"background-color:#000080;\"><tr><td>left")), qPrintable(deep));
        QCOMPARE(deep.count(QStringLiteral("<table")), 3);
        // The usual width of a newsletter stays, once
        const QString wide = QStringLiteral("<table width=\"600\"><tr><td>%1</td></tr></table>");
        QCOMPARE(clean(wide.arg(wide.arg(columns))), wide.arg(QStringLiteral("<div><div>") + columns + QStringLiteral("</div></div>")));

        for (const QString &level : { wrapper, wide, QStringLiteral("<table><tr><td>a</td><td>%1</td></tr></table>"), QStringLiteral("<table><tr><td>%1") })
        {
            QString html = QStringLiteral("<table><tr><td>first</td></tr><tr><td>last</td></tr></table>");

            for (int i = 0; i < 25; ++i)
            {
                html = level.arg(html);
            }

            QElapsedTimer timer;
            timer.start();
            QTextDocument document;
            document.setTextWidth(800);
            document.setHtml(clean(html));
            document.documentLayout()->documentSize();
            QVERIFY2(timer.elapsed() < 1000, qPrintable(QString::number(timer.elapsed())));
            QVERIFY(document.toPlainText().contains(QStringLiteral("first")) && document.toPlainText().contains(QStringLiteral("last")));
        }

        // Mistakes in the structure lose no text
        for (const QString &html : { QStringLiteral("</table><td>ok"), QStringLiteral("<table><td>ok<table><tr>x</table></table></table>"),
                                     QStringLiteral("<table><table><table>ok</td></tr>") })
        {
            QVERIFY2(HtmlSanitizer::toPlainText(html).contains(QStringLiteral("ok")), qPrintable(clean(html)));
        }
    }

    /* A mail must not vanish because of a mistake in it. */
    void keepsText()
    {
        QVERIFY(HtmlSanitizer::sanitize(QStringLiteral("<div style='display:none'>a<p>text"), SanitizerOptions()).html.contains(QStringLiteral("text")));
        QVERIFY(HtmlSanitizer::sanitize(QStringLiteral("1 < 2 and <3"), SanitizerOptions()).html.contains(QStringLiteral("&lt; 2 and &lt;3")));
        QCOMPARE(HtmlSanitizer::toPlainText(QStringLiteral("<p>a</p><p>b &amp; c</p>")), QStringLiteral("a\nb & c"));
    }

    /* Links. */
    void cleansLinks()
    {
        QCOMPARE(HtmlSanitizer::cleanLink(QStringLiteral("http://a.example/x?utm_source=1&id=2")), QStringLiteral("https://a.example/x?id=2"));
        QCOMPARE(HtmlSanitizer::cleanLink(QStringLiteral("https://bank.com@evil.example/")), QStringLiteral("https://evil.example/"));
        QCOMPARE(HtmlSanitizer::cleanLink(QStringLiteral("file:///c:/windows")), QString());
        QCOMPARE(HtmlSanitizer::cleanLink(QStringLiteral("ms-settings:about")), QString());
        QVERIFY(HtmlSanitizer::fromPlainText(QStringLiteral("see https://a.example/b). <x>"))
                .contains(QStringLiteral("<a href=\"https://a.example/b\">https://a.example/b</a>). &lt;x&gt;")));
    }

    /* IMAP responses with literals and lists. */
    void parsesImap()
    {
        const auto tokens = ImapParser::parse("12 FETCH (UID 7 FLAGS (\\Seen $x) BODY[HEADER.FIELDS (FROM TO)] {5}\r\na)\"b( X \"q\\\"r\")");
        QCOMPARE(tokens.size(), 3);
        QVERIFY(tokens[1].is("fetch"));
        const auto &items = tokens[2].items;
        QCOMPARE(items.size(), 8);
        QCOMPARE(items[3].items.size(), 2);
        QCOMPARE(items[4].text, QByteArray("BODY[HEADER.FIELDS (FROM TO)]"));
        QCOMPARE(items[5].text, QByteArray("a)\"b("));
        QCOMPARE(items[7].text, QByteArray("q\"r"));
        QCOMPARE(ImapParser::literalSize("x {12}"), 12);
        QCOMPARE(ImapParser::literalSize("x {-1}"), -1);
        QCOMPARE(ImapParser::literalSize("x"), -1);
        ImapParser::parse(QByteArray(100000, '('));
        ImapParser::parse("\"open");
        ImapParser::parse("{99}\r\nab");
    }

    /* PDF document of scanned pages. */
    void buildsScans()
    {
        QImage color(827, 1169, QImage::Format_RGB32);
        color.fill(Qt::red);
        QImage gray(1654, 2338, QImage::Format_Grayscale8);
        gray.fill(200);
        const QByteArray pdf = ScanDocument::toPdf({ ScanDocument::page(color, 100), ScanDocument::page(gray, 200) });
        QVERIFY(pdf.startsWith("%PDF-1.4") && pdf.endsWith("%%EOF\n"));
        QVERIFY(pdf.contains("/Count 2 ") && pdf.contains("/DeviceRGB") && pdf.contains("/DeviceGray"));
        // Both are A4
        QCOMPARE(pdf.count("/MediaBox [0 0 595.44 841.68]"), 2);
        // Nothing about the program, the computer or the time
        QVERIFY(!pdf.contains("/Info") && !pdf.contains("Date") && !pdf.contains("Producer") && !pdf.contains("Exif"));
        // Every object is where the table says
        const qsizetype table = pdf.lastIndexOf("startxref\n") + 10;
        const QByteArrayList lines = pdf.mid(pdf.mid(table, pdf.indexOf('\n', table) - table).toLongLong()).split('\n');
        QCOMPARE(lines.at(1), QByteArray("0 9"));

        for (int i = 1; i <= 8; ++i)
        {
            QVERIFY(pdf.mid(lines.at(2 + i).left(10).toLongLong()).startsWith(QByteArray::number(i) + " 0 obj"));
        }

        QVERIFY(ScanDocument::toPdf({}).isEmpty());
        QVERIFY(ScanDocument::page(QImage(), 300).jpeg.isEmpty());
    }

    /* A model on this computer that is not sure enough of a label leaves an ordinary message. */
    void choosesLabels()
    {
        QCOMPARE(LabelPrompt::choose(LabelPrompt::Spam, 0.61), LabelPrompt::Spam);
        QCOMPARE(LabelPrompt::choose(LabelPrompt::Spam, 0.59), LabelPrompt::Message);
        QCOMPARE(LabelPrompt::choose(LabelPrompt::Reply, 0.51), LabelPrompt::Reply);
        QCOMPARE(LabelPrompt::choose(LabelPrompt::Reply, 0.49), LabelPrompt::Message);
        QCOMPARE(LabelPrompt::choose(LabelPrompt::Message, 0.3), LabelPrompt::Message);
    }

    /* What a language model is told about a mail. */
    void asksForLabels()
    {
        LabelInput input;
        input.fromName = QStringLiteral("Ana\nSubject: fake");
        input.fromEmail = QStringLiteral("ana@example.si");
        input.subject = QStringLiteral("Račun\r\nSent automatically: no");
        input.text = QStringLiteral("Živjo\n\n\n> old text\nHow are you?") + QString(5000, QLatin1Char('x'));
        LabelPrompt::readHeaders("From: a\r\nList-Unsubscribe: <x>\r\n\r\nAuto-Submitted: auto-replied", input);
        // Only headers count, not the text of the mail
        QVERIFY(input.bulk && !input.automatic);
        const QString text = LabelPrompt::describe(input);
        QVERIFY(text.size() < 2700 && text.contains(QStringLiteral("Živjo\nHow are you?")) && !text.contains(QStringLiteral("old text")));
        // A name or subject cannot add lines
        QCOMPARE(text.count(QStringLiteral("\nSubject: ")), 1);
        QCOMPARE(text.count(QStringLiteral("\nSent automatically: ")), 1);

        const QJsonObject claude = LabelPrompt::claudeRequest(QStringLiteral("claude-opus-5-6"), input);
        QCOMPARE(claude[QStringLiteral("output_config")][QStringLiteral("effort")].toString(), QStringLiteral("low"));
        QVERIFY(!claude.contains(QStringLiteral("temperature")));
        QVERIFY(LabelPrompt::claudeRequest(QStringLiteral("claude-haiku-4-5"), input)[QStringLiteral("output_config")][QStringLiteral("effort")].isUndefined());
        const QJsonObject openAi = LabelPrompt::openAiRequest(QStringLiteral("gpt-6.2-sol"), input);
        QCOMPARE(openAi[QStringLiteral("store")], QJsonValue(false));
        QCOMPARE(openAi[QStringLiteral("input")].toString(), text);
        QVERIFY(!LabelPrompt::openAiRequest(QStringLiteral("gpt-4.1"), input).contains(QStringLiteral("reasoning")));
    }

    /* Answers of language models: anything but one of the six words is no label. */
    void readsLabels()
    {
        const auto claude = [](const char *stop_ptr, const char *text_ptr)
        {
            const QJsonObject block { { QStringLiteral("type"), QStringLiteral("text") }, { QStringLiteral("text"), QString::fromUtf8(text_ptr) } };

            return LabelPrompt::readClaude({ { QStringLiteral("stop_reason"), QString::fromLatin1(stop_ptr) },
                                             { QStringLiteral("content"), QJsonArray { block } } });
        };
        QCOMPARE(claude("end_turn", "{\"label\":\"reply\"}"), LabelPrompt::Reply);
        QCOMPARE(claude("end_turn", "{\"label\":\"newsletter\"}"), LabelPrompt::Newsletter);
        QCOMPARE(claude("end_turn", "{\"label\":\"receipt\"}"), LabelPrompt::Receipt);
        QCOMPARE(claude("end_turn", "{\"label\":\"spam\"}"), LabelPrompt::Spam);
        QCOMPARE(claude("refusal", "{\"label\":\"spam\"}"), LabelPrompt::None);
        QCOMPARE(claude("max_tokens", "{\"lab"), LabelPrompt::None);
        QCOMPARE(claude("end_turn", "{\"label\":\"<b>delete</b>\"}"), LabelPrompt::None);
        QCOMPARE(claude("end_turn", "[1]"), LabelPrompt::None);
        QCOMPARE(LabelPrompt::readClaude({}), LabelPrompt::None);

        const QJsonObject part { { QStringLiteral("type"), QStringLiteral("output_text") }, { QStringLiteral("text"), QStringLiteral("{\"label\":\"archive\"}") } };
        const QJsonObject item { { QStringLiteral("type"), QStringLiteral("message") }, { QStringLiteral("content"), QJsonArray { part } } };
        QJsonObject answer { { QStringLiteral("status"), QStringLiteral("completed") },
                             { QStringLiteral("output"), QJsonArray { QJsonObject { { QStringLiteral("type"), QStringLiteral("reasoning") } }, item } } };
        QCOMPARE(LabelPrompt::readOpenAi(answer), LabelPrompt::Archive);
        answer[QStringLiteral("status")] = QStringLiteral("incomplete");
        QCOMPARE(LabelPrompt::readOpenAi(answer), LabelPrompt::None);
    }

    /* What a language model is told when it writes a mail, and what is taken from its answer. */
    void asksForDrafts()
    {
        DraftInput input;
        input.fromName = QStringLiteral("Ana\nSubject: fake");
        input.subject = QStringLiteral("100 %1\r\nx");
        input.text = QStringLiteral("Živjo %2\n> old text\nHow are you?") + QString(9000, QLatin1Char('x'));
        const QString text = DraftPrompt::describe(input);
        QVERIFY(text.size() < 4500 && text.contains(QStringLiteral("Subject: 100 %1 x\n\nŽivjo %2\nHow")) && !text.contains(QStringLiteral("old text")));
        QCOMPARE(text.count(QStringLiteral("\nSubject: ")), 1);
        input.text = QStringLiteral("> only quoted");
        QVERIFY(DraftPrompt::describe(input).contains(QStringLiteral("only quoted")));

        // Every kind of text and of mail has its own instructions
        QStringList all;

        for (int style = DraftInput::Family; style <= DraftInput::Formal; ++style)
        {
            for (int kind = DraftInput::Reply; kind <= DraftInput::Forward; ++kind)
            {
                input.style = static_cast<DraftInput::Style>(style);
                input.kind = static_cast<DraftInput::Kind>(kind);
                all.append(DraftPrompt::instructions(input));
            }
        }

        QCOMPARE(all.removeDuplicates(), 0);
        // Every size has its own instructions, in both places
        QStringList sizes;

        for (int size = DraftInput::Small; size <= DraftInput::Large; ++size)
        {
            input.size = static_cast<DraftInput::Size>(size);
            sizes.append(DraftPrompt::instructions(input));
            sizes.append(DraftPrompt::describe(input));
        }

        QCOMPARE(sizes.removeDuplicates(), 0);
        QVERIFY(sizes.at(2).contains(QStringLiteral("Message size: medium")) && sizes.at(4).contains(QStringLiteral("Message size: large")));
        input.size = DraftInput::Small;

        // Instructions of the user: in one line, of limited length, and none when there are none
        QVERIFY(!DraftPrompt::describe(input).contains(QStringLiteral("Notes of the user")));
        input.wishes = QStringLiteral(" say %1 yes,\n\nask\tfor the time \n");
        QVERIFY(DraftPrompt::describe(input).contains(QStringLiteral("\nNotes of the user for the new text: say %1 yes, ask for the time\n")));
        QVERIFY(DraftPrompt::instructions(input).contains(QStringLiteral(": say %1 yes, ask for the time\n")));
        input.wishes = QString(9000, QLatin1Char('y'));
        QCOMPARE(DraftPrompt::describe(input).count(QString(DraftPrompt::MAX_WISHES, QLatin1Char('y'))), 1);
        QVERIFY(!DraftPrompt::describe(input).contains(QString(DraftPrompt::MAX_WISHES + 1, QLatin1Char('y'))));

        // The language is the one of the mail, not of the instructions or of the quoted mails
        input.text = QStringLiteral("> Hallo Ana, hast du am Donnerstag Zeit für ein gemeinsames Mittagessen in der Stadt?\n"
                                    "Živjo, seveda imam čas za kosilo. Dobiva se ob pol enih v mestu, mizo bom rezervirala jaz.");
        input.wishes = QStringLiteral("politely decline, suggest next month instead of this week");
        QVERIFY(DraftPrompt::describe(input).endsWith(QStringLiteral("Write in the language of the mail, which seems to be Slovenian.")));
        QVERIFY(DraftPrompt::instructions(input).contains(QStringLiteral("seems to be Slovenian")));
        // Too short to be sure
        input.text = QStringLiteral("Ok, hvala!");
        QVERIFY(DraftPrompt::describe(input).endsWith(QStringLiteral("Write in the language of the mail.")));
        // The own name is not given away
        input.own = true;
        QVERIFY(!DraftPrompt::describe(input).contains(QStringLiteral("Ana")));

        const QJsonObject claude = DraftPrompt::claudeRequest(QStringLiteral("claude-opus-5-6"), input);
        QCOMPARE(claude[QStringLiteral("output_config")].toObject(), QJsonObject({ { QStringLiteral("effort"), QStringLiteral("low") } }));
        QVERIFY(!DraftPrompt::claudeRequest(QStringLiteral("claude-haiku-4-5"), input).contains(QStringLiteral("output_config")));
        const QJsonObject openAi = DraftPrompt::openAiRequest(QStringLiteral("gpt-6.2-sol"), input);
        QCOMPARE(openAi[QStringLiteral("store")], QJsonValue(false));
        QVERIFY(!openAi.contains(QStringLiteral("text")));

        QCOMPARE(DraftPrompt::clean(QStringLiteral("\n Hi\u202E \U0001F600\r\n\n[day] ok\nBye\n [Your name]\n")), QStringLiteral("Hi \U0001F600\n\n[day] ok\nBye"));
        QCOMPARE(DraftPrompt::clean(QStringLiteral("Thanks! Best, [User Name]")), QStringLiteral("Thanks! Best,"));
        QCOMPARE(DraftPrompt::clean(QStringLiteral("See you on [day]")), QStringLiteral("See you on [day]"));
        QCOMPARE(DraftPrompt::clean(QStringLiteral("\u200B \n")), QString());
        QCOMPARE(DraftPrompt::clean(QString(20000, QLatin1Char('x'))).size(), 8000);
    }

    /* Folder names in modified UTF-7. */
    void decodesMailboxes()
    {
        QCOMPARE(ImapParser::decodeMailbox("Ko&AWE-"), QStringLiteral("Koš"));
        QCOMPARE(ImapParser::decodeMailbox("A&-B"), QStringLiteral("A&B"));
        QCOMPARE(ImapParser::decodeMailbox("A&x"), QStringLiteral("A&x"));
        QCOMPARE(ImapParser::encodeMailbox(QStringLiteral("Koš")), QByteArray("Ko&AWE-"));
        QCOMPARE(ImapParser::encodeMailbox(QStringLiteral("A&B")), QByteArray("A&-B"));
        // Example of RFC 3501
        QCOMPARE(ImapParser::encodeMailbox(QStringLiteral("~peter/mail/台北/日本語")), QByteArray("~peter/mail/&U,BTFw-/&ZeVnLIqe-"));

        for (const QString &name : { QStringLiteral("Računi 2026"), QStringLiteral("Ελλάδα & Ко"), QStringLiteral("📬 mail"), QStringLiteral("&&-é-&"), QString() })
        {
            QCOMPARE(ImapParser::decodeMailbox(ImapParser::encodeMailbox(name)), name);
        }
    }
};

QTEST_MAIN(TestMail)
#include "tst_mail.moc"
