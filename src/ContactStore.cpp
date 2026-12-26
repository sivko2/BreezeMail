#include "ContactStore.h"

#include "Mime.h"
#include "SecureMemory.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

// Name of the encrypted registry value
static const char *const CONTACTS_KEY = "Contacts";
// Largest number of proposals while typing
static const int MAX_PROPOSALS = 6;
// Stored names of the types, in the order of ContactStore::Type
static const QStringList TYPE_KEYS = { QStringLiteral("family"), QStringLiteral("friend"), QStringLiteral("colleague"),
                                       QStringLiteral("acquaintance"), QStringLiteral("formal"), QStringLiteral("other") };

ContactStore::ContactStore(Settings *settings_ptr, QObject *parent_ptr)
    : QAbstractListModel(parent_ptr)
    , m_settings_ptr(settings_ptr)
{
    QByteArray json = m_settings_ptr->encryptedValue(QString::fromLatin1(CONTACTS_KEY));
    const QJsonArray array = QJsonDocument::fromJson(json).array();
    SecureMemory::wipe(json);

    for (const QJsonValue &value : array)
    {
        const QJsonObject object = value.toObject();
        const qsizetype type = TYPE_KEYS.indexOf(object.value(QLatin1String("type")).toString());
        m_contacts.append({ object.value(QLatin1String("name")).toString(), object.value(QLatin1String("email")).toString(),
                            object.value(QLatin1String("trusted")).toBool(), type < 0 ? OtherType : static_cast<Type>(type) });
    }
}

int ContactStore::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant ContactStore::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_contacts.size())
    {
        return QVariant();
    }

    const Contact &contact = m_contacts.at(index.row());

    switch (role)
    {
    case NameRole:
        return contact.name;

    case EmailRole:
        return contact.email;

    case TrustedRole:
        return contact.trusted;

    case TypeRole:
        return static_cast<int>(contact.type);

    default:
        return QVariant();
    }
}

QHash<int, QByteArray> ContactStore::roleNames() const
{
    return { { NameRole, "name" }, { EmailRole, "email" }, { TrustedRole, "trusted" }, { TypeRole, "type" } };
}

int ContactStore::count() const
{
    return static_cast<int>(m_contacts.size());
}

QString ContactStore::save(const QString &oldEmail, const QString &name, const QString &email, bool trusted, int type)
{
    const QString address = email.trimmed();

    if (!Mime::isValidAddress(address))
    {
        return tr("This is not a valid mail address.");
    }

    const int existing = indexOf(address);
    int row = oldEmail.isEmpty() ? existing : indexOf(oldEmail);

    if (existing >= 0 && existing != row)
    {
        return tr("There already is a contact with this address.");
    }

    beginResetModel();

    if (row < 0)
    {
        m_contacts.append(Contact());
        row = static_cast<int>(m_contacts.size()) - 1;
    }

    const Type newType = type >= FamilyType && type <= OtherType ? static_cast<Type>(type) : m_contacts.at(row).type;
    m_contacts[row] = { name.simplified(), address, trusted, newType };
    write();
    endResetModel();
    emit countChanged();

    return QString();
}

void ContactStore::remove(const QString &email)
{
    const int row = indexOf(email);

    if (row < 0)
    {
        return;
    }

    beginRemoveRows(QModelIndex(), row, row);
    m_contacts.removeAt(row);
    write();
    endRemoveRows();
    emit countChanged();
}

bool ContactStore::contains(const QString &email) const
{
    return indexOf(email) >= 0;
}

int ContactStore::typeOf(const QString &addresses) const
{
    const QList<MailAddress> list = Mime::parseAddresses(addresses);

    for (const MailAddress &address : list)
    {
        const int row = indexOf(address.email);

        if (row >= 0)
        {
            return m_contacts.at(row).type;
        }
    }

    return KeepType;
}

QStringList ContactStore::complete(const QString &text) const
{
    const QString start = text.trimmed();
    QStringList result;

    if (start.isEmpty())
    {
        return result;
    }

    for (const Contact &contact : m_contacts)
    {
        const bool matches = contact.email.startsWith(start, Qt::CaseInsensitive)
            || contact.name.startsWith(start, Qt::CaseInsensitive)
            || contact.name.contains(QLatin1Char(' ') + start, Qt::CaseInsensitive);

        if (matches && result.size() < MAX_PROPOSALS)
        {
            result.append(MailAddress { contact.name, contact.email }.toString());
        }
    }

    return result;
}

bool ContactStore::isTrusted(const QString &email) const
{
    const int row = indexOf(email);

    return row >= 0 && m_contacts.at(row).trusted;
}

int ContactStore::indexOf(const QString &email) const
{
    for (int i = 0; i < m_contacts.size(); ++i)
    {
        if (m_contacts.at(i).email.compare(email.trimmed(), Qt::CaseInsensitive) == 0)
        {
            return i;
        }
    }

    return -1;
}

void ContactStore::write()
{
    std::sort(m_contacts.begin(), m_contacts.end(), [](const Contact &left, const Contact &right)
    {
        const QString leftKey = left.name.isEmpty() ? left.email : left.name;
        const QString rightKey = right.name.isEmpty() ? right.email : right.name;

        return leftKey.localeAwareCompare(rightKey) < 0;
    });

    QJsonArray array;

    for (const Contact &contact : std::as_const(m_contacts))
    {
        array.append(QJsonObject { { QLatin1String("name"), contact.name }, { QLatin1String("email"), contact.email },
                                   { QLatin1String("trusted"), contact.trusted },
                                   { QLatin1String("type"), TYPE_KEYS.at(contact.type) } });
    }

    QByteArray json = array.isEmpty() ? QByteArray() : QJsonDocument(array).toJson(QJsonDocument::Compact);
    m_settings_ptr->setEncryptedValue(QString::fromLatin1(CONTACTS_KEY), json);
    SecureMemory::wipe(json);
}
