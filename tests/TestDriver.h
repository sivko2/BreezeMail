#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>

class MailEngine;
class QQmlApplicationEngine;

// Drives the test variant of BreezeMail (BREEZE_TEST): adds an account on the server of
// tests/fake_server.py, uses the main window like a user would and saves pictures of it.
// It is not part of the released application.
class TestDriver : public QObject
{
    Q_OBJECT

public:
    /*
     * Clears the test registry key and accepts the certificate authority named in
     * BREEZE_TEST_CA.
     */
    static void prepare();

    /*
     * Starts the steps.
     *
     * Parameters:
     * - qml_ptr: User interface.
     * - mail_ptr: Mail engine.
     */
    TestDriver(QQmlApplicationEngine *qml_ptr, MailEngine *mail_ptr);

private:
    /*
     * Runs the next step and starts the timer for the one after it.
     */
    void next();

    /*
     * Saves a picture of a window.
     *
     * Parameters:
     * - name: File name without extension.
     * - title: Beginning of the window title, empty for the main window.
     */
    void shot(const QString &name, const QString &title = QString());

    /*
     * Checks the types of contacts: box, saving and storage. Leaves two contacts in the list.
     */
    void checkContactTypes();

    /*
     * Writes the result of a check and remembers failures.
     *
     * Parameters:
     * - ok: Result.
     * - name: What was checked.
     */
    void check(bool ok, const QString &name);

    /*
     * Checks what a server on this computer cannot show: DNS over HTTPS, real certificates and
     * the refusal of a bad one. Nobody signs in. Runs when BREEZE_TEST_ONLINE is set.
     */
    void checkOnline();

    /*
     * Opens the real scanners and applies the settings, without scanning. Runs when BREEZE_TEST_SCANNER is set.
     */
    void checkScanner();

    /*
     * Checks the built-in mail providers and the setting "Start at login".
     */
    void checkProvidersAndStart();

    /*
     * Labels the inbox with local copies of Claude and ChatGPT.
     */
    void checkLabels();

    /*
     * Answers and forwards the mail that is shown with the question about a language model: with a local
     * copy of Claude, without one, with a wrong key and given up. Leaves an answer without its text open.
     */
    void checkWriting();

    /*
     * Downloads a real language model from the test server and labels the inbox with it. Runs when
     * BREEZE_TEST_MODEL is set; the server then needs the folder with the models.
     */
    void checkLocalModel();

    /*
     * New mails must appear in the open list: at the top of the window, and also when the server
     * reports them between two checks.
     */
    void checkArrivals();

    /*
     * Goes through all languages with every window open, saves pictures of them and lists texts
     * that do not fit ("clipped"), and checks how the choice is stored.
     */
    void checkLanguages();

    /*
     * Creates, renames and deletes folders and moves mails between them.
     */
    void checkFolders();

    /*
     * Opens an attachment of the shown mail with another program.
     *
     * Parameters:
     * - pane_ptr: Pane that shows the mail.
     */
    void checkAttachment(QObject *pane_ptr);

    /*
     * Plays the browser and Microsoft's sign-in page: checks the address and returns to BreezeMail.
     *
     * Parameters:
     * - url: Address BreezeMail opens.
     */
    Q_INVOKABLE void browse(const QUrl &url);

    /*
     * Stands for the program that shows an attachment.
     *
     * Parameters:
     * - url: File.
     */
    Q_INVOKABLE void viewFile(const QUrl &url);

    /*
     * Returns: True while the notification about new mail is on the screen.
     */
    bool toastVisible() const;

    // Answers of BreezeMail to the browser, as HTTP status codes
    QStringList m_pages;
    // User interface
    QQmlApplicationEngine *m_qml_ptr;
    // Mail engine
    MailEngine *m_mail_ptr;
    // Number of mails before a deletion
    int m_count;
    // Number of the next step
    int m_step;
    // Number of failed checks
    int m_failures;
    // Results of sending
    QStringList m_sent;
    // Requests for a password
    QStringList m_passwords;
    // File given to the other program
    QString m_viewed;
};
