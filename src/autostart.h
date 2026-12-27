#pragma once

#include <QString>

// The entry in ~/.config/autostart that starts a program at login.
class Autostart
{
public:
    Autostart(const QString &file, const QString &program) : m_file(file), m_program(program) {}

    // False too if the desktop has turned the entry off, or if the program it
    // starts is gone.
    bool isEnabled() const;
    bool setEnabled(bool enabled, QString *error);

    // As one argument of an Exec line in a desktop file.
    static QString quoted(const QString &argument);

private:
    QString m_file;
    QString m_program;
};
