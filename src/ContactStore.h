#pragma once

#include "Settings.h"

#include <QAbstractListModel>
#include <QList>

// Address book, kept in the registry and encrypted with Windows DPAPI. A contact can be
// trusted: only then are the remote pictures of its mails loaded without asking.
class ContactStore : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    // Columns for QML
    enum Role
    {
        NameRole = Qt::UserRole + 1,   // Display name
        EmailRole,                     // Address
        TrustedRole,                   // Remote pictures are loaded without asking
        TypeRole                       // Type
    };

    // What a contact is to the user, in the order of the box in ContactsWindow.qml. DraftInput::Style begins in the same order
    enum Type
    {
        KeepType = -1,      // For save: leaves the type as it is; from typeOf: not a contact
        FamilyType,         // Family member
        FriendType,         // Friend
        ColleagueType,      // Colleague
        AcquaintanceType,   // Acquaintance
        FormalType,         // Formal person
        OtherType           // Everybody else, also contacts without a stored type
    };
    Q_ENUM(Type)

    /*
     * Loads the contacts.
     *
     * Parameters:
     * - settings_ptr: Encrypted storage.
     * - parent_ptr: Owning QObject.
     */
    explicit ContactStore(Settings *settings_ptr, QObject *parent_ptr = nullptr);

    /*
     * Returns: Number of contacts.
     *
     * Parameters:
     * - parent: Unused, the model is a list.
     */
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;

    /*
     * Reads a value.
     *
     * Parameters:
     * - index: Contact.
     * - role: Column.
     *
     * Returns: Value.
     */
    QVariant data(const QModelIndex &index, int role) const override;

    /*
     * Returns: Column names for QML.
     */
    QHash<int, QByteArray> roleNames() const override;

    /*
     * Returns: Number of contacts.
     */
    int count() const;

    /*
     * Adds or changes a contact.
     *
     * Parameters:
     * - oldEmail: Address of the contact to change, empty to add one.
     * - name: Display name.
     * - email: Address.
     * - trusted: True to load remote pictures of its mails.
     * - type: One of Type. KeepType keeps the type of a known contact; a new one becomes OtherType.
     *
     * Returns: Error text, empty on success.
     */
    Q_INVOKABLE QString save(const QString &oldEmail, const QString &name, const QString &email, bool trusted, int type = KeepType);

    /*
     * Removes a contact.
     *
     * Parameters:
     * - email: Address.
     */
    Q_INVOKABLE void remove(const QString &email);

    /*
     * Tells whether an address is in the address book.
     *
     * Parameters:
     * - email: Address.
     *
     * Returns: True when it is.
     */
    Q_INVOKABLE bool contains(const QString &email) const;

    /*
     * Finds the type of the first known contact among recipients.
     *
     * Parameters:
     * - addresses: Addresses as in an address box.
     *
     * Returns: One of Type, KeepType when none of them is a contact.
     */
    Q_INVOKABLE int typeOf(const QString &addresses) const;

    /*
     * Finds contacts for the text typed into an address box.
     *
     * Parameters:
     * - text: Beginning of a name, of a word in it, or of an address.
     *
     * Returns: Up to six addresses with display names.
     */
    Q_INVOKABLE QStringList complete(const QString &text) const;

    /*
     * Tells whether remote pictures of a sender are loaded without asking.
     *
     * Parameters:
     * - email: Address.
     *
     * Returns: True for trusted contacts.
     */
    bool isTrusted(const QString &email) const;

signals:
    // Contacts were added or removed
    void countChanged();

private:
    // Entry of the address book
    struct Contact
    {
        // Display name
        QString name;
        // Address
        QString email;
        // Remote pictures are loaded without asking
        bool trusted = false;
        // What the contact is to the user
        Type type = OtherType;
    };

    /*
     * Finds a contact.
     *
     * Parameters:
     * - email: Address.
     *
     * Returns: Position or -1.
     */
    int indexOf(const QString &email) const;

    /*
     * Sorts and writes the contacts.
     */
    void write();

    // Encrypted storage
    Settings *m_settings_ptr;
    // Contacts sorted by name
    QList<Contact> m_contacts;
};
