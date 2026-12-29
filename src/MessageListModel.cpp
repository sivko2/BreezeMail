#include "MessageListModel.h"

#include <QLocale>

/*
 * Formats the date of a mail for the list.
 *
 * Parameters:
 * - date: Date.
 *
 * Returns: Time today, day this year, otherwise the full date.
 */
static QString shortDate(const QDateTime &date)
{
    const QDate today = QDate::currentDate();

    if (!date.isValid())
    {
        return QString();
    }

    if (date.date() == today)
    {
        return date.toString(QStringLiteral("HH:mm"));
    }

    if (date.date().year() == today.year())
    {
        return QLocale().toString(date, MessageListModel::tr("d MMM", "Date format: day and short month"));
    }

    return QLocale().toString(date, MessageListModel::tr("d MMM yyyy", "Date format: day, short month and year"));
}

MessageListModel::MessageListModel(QObject *parent_ptr)
    : QAbstractListModel(parent_ptr)
    , m_showRecipients(false)
{
}

int MessageListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant MessageListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_headers.size())
    {
        return QVariant();
    }

    const MailHeader &header = m_headers.at(index.row());

    switch (role)
    {
    case UidRole:
        return header.uid;

    case PersonRole:
        return m_showRecipients ? tr("To: %1").arg(header.to) : header.fromName;

    case EmailRole:
        return header.fromEmail;

    case SubjectRole:
        return header.subject;

    case DateRole:
        return shortDate(header.date);

    case SeenRole:
        return header.seen;

    case FlaggedRole:
        return header.flagged;

    case AnsweredRole:
        return header.answered;

    case AttachmentsRole:
        return header.attachments;

    case LabelRole:
        return header.label;

    case SureRole:
        return header.sure;

    default:
        return QVariant();
    }
}

QHash<int, QByteArray> MessageListModel::roleNames() const
{
    return { { UidRole, "uid" }, { PersonRole, "person" }, { EmailRole, "email" }, { SubjectRole, "subject" },
             { DateRole, "date" }, { SeenRole, "seen" }, { FlaggedRole, "flagged" }, { AnsweredRole, "answered" },
             { AttachmentsRole, "attachments" }, { LabelRole, "label" }, { SureRole, "sure" } };
}

void MessageListModel::retranslate()
{
    if (!m_headers.isEmpty())
    {
        emit dataChanged(index(0), index(count() - 1), { PersonRole, DateRole });
    }
}

int MessageListModel::count() const
{
    return static_cast<int>(m_headers.size());
}

void MessageListModel::setHeaders(const QList<MailHeader> &headers, bool showRecipients)
{
    const int before = count();

    // Another kind of folder: nothing can be kept
    if (showRecipients != m_showRecipients || headers.isEmpty() || m_headers.isEmpty())
    {
        beginResetModel();
        m_headers = headers;
        m_showRecipients = showRecipients;
        endResetModel();
    }
    else
    {
        // Both lists are sorted by falling identifiers and are merged
        qsizetype row = 0;

        for (const MailHeader &header : headers)
        {
            while (row < m_headers.size() && m_headers.at(row).uid > header.uid)
            {
                beginRemoveRows(QModelIndex(), static_cast<int>(row), static_cast<int>(row));
                m_headers.removeAt(row);
                endRemoveRows();
            }

            if (row < m_headers.size() && m_headers.at(row).uid == header.uid)
            {
                m_headers[row] = header;
                emit dataChanged(index(static_cast<int>(row)), index(static_cast<int>(row)));
            }
            else
            {
                beginInsertRows(QModelIndex(), static_cast<int>(row), static_cast<int>(row));
                m_headers.insert(row, header);
                endInsertRows();
            }

            ++row;
        }

        if (row < m_headers.size())
        {
            beginRemoveRows(QModelIndex(), static_cast<int>(row), count() - 1);
            m_headers.resize(row);
            endRemoveRows();
        }
    }

    if (before != count())
    {
        emit countChanged();
    }
}

bool MessageListModel::update(quint32 uid, const std::function<void(MailHeader &)> &change)
{
    const int row = indexOf(uid);

    if (row < 0)
    {
        return false;
    }

    change(m_headers[row]);
    emit dataChanged(index(row), index(row));

    return true;
}

void MessageListModel::remove(quint32 uid)
{
    const int row = indexOf(uid);

    if (row < 0)
    {
        return;
    }

    beginRemoveRows(QModelIndex(), row, row);
    m_headers.removeAt(row);
    endRemoveRows();
    emit countChanged();
}

int MessageListModel::indexOf(quint32 uid) const
{
    for (int i = 0; i < m_headers.size(); ++i)
    {
        if (m_headers.at(i).uid == uid)
        {
            return i;
        }
    }

    return -1;
}

QVariantMap MessageListModel::get(int row) const
{
    QVariantMap result;

    if (row < 0 || row >= m_headers.size())
    {
        return result;
    }

    const QHash<int, QByteArray> names = roleNames();

    for (auto it = names.constBegin(); it != names.constEnd(); ++it)
    {
        result.insert(QString::fromLatin1(it.value()), data(index(row), it.key()));
    }

    return result;
}
