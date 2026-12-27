#include "autostart.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace
{
// Reads the first argument of an Exec line: the opposite of quoted().
QString programOf(const QString &exec)
{
    // The file format's own escapes come first.
    QString value;
    for (int i = 0; i < exec.size(); ++i) {
        if (exec[i] == QLatin1Char('\\') && i + 1 < exec.size())
            ++i;
        value += exec[i];
    }
    QString program;
    if (value.startsWith(QLatin1Char('"'))) {
        for (int i = 1; i < value.size() && value[i] != QLatin1Char('"'); ++i) {
            if (value[i] == QLatin1Char('\\') && i + 1 < value.size())
                ++i;
            program += value[i];
        }
    } else {
        program = value.section(QLatin1Char(' '), 0, 0);
    }
    return program.replace(QLatin1String("%%"), QLatin1String("%"));
}
}

QString Autostart::quoted(const QString &argument)
{
    QString result;
    for (const QChar c : argument) {
        if (QStringLiteral("\"`$\\").contains(c))
            result += QLatin1Char('\\');
        result += c;
    }
    result.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    result.replace(QLatin1Char('%'), QLatin1String("%%"));
    return QLatin1Char('"') + result + QLatin1Char('"');
}

bool Autostart::isEnabled() const
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    bool runs = false;
    for (const QString &line : QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'))) {
        const QString key = line.section(QLatin1Char('='), 0, 0).trimmed();
        const QString value = line.section(QLatin1Char('='), 1).trimmed();
        if (key == QLatin1String("Hidden") && value == QLatin1String("true"))
            return false;
        if (key == QLatin1String("Exec")) {
            const QString program = programOf(value);
            // A bare name is looked up at login.
            runs = !program.isEmpty() && (!program.contains(QLatin1Char('/')) || QFileInfo(program).isExecutable());
        }
    }
    return runs;
}

bool Autostart::setEnabled(bool enabled, QString *error)
{
    if (!enabled) {
        QFile file(m_file);
        if (!file.exists() || file.remove())
            return true;
        *error = QStringLiteral("%1: %2").arg(m_file, file.errorString());
        return false;
    }

    QDir().mkpath(QFileInfo(m_file).path());
    QSaveFile file(m_file);
    const QString entry = QStringLiteral("[Desktop Entry]\n"
                                         "Type=Application\n"
                                         "Name=mosk\n"
                                         "Comment=On-screen keyboard, hidden in the tray until you need it\n"
                                         "Exec=%1 --hide\n"
                                         "Icon=input-keyboard-virtual\n");
    if (file.open(QIODevice::WriteOnly) && file.write(entry.arg(quoted(m_program)).toUtf8()) > 0
        && file.commit())
        return true;
    *error = QStringLiteral("%1: %2").arg(m_file, file.errorString());
    return false;
}
