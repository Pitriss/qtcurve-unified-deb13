#pragma once
#include <QWidget>
class KConfig;
namespace QtCurve {
class KWinConfig : public QWidget {
    Q_OBJECT
public:
    KWinConfig(KConfig *, QWidget *parent) : QWidget(parent) {}
    void setNote(const QString &) {}
    void load(KConfig *) {}
    void save(KConfig *) {}
    bool ok() const { return false; }
    void defaults() {}
Q_SIGNALS:
    void changed();
};
}
