#pragma once
#include <QColor>
#include <QObject>
#include <QString>

struct ThemeColors {
    QColor background,surface,input,text,muted,border,hover,selection,selectionText;
    QColor accent,accentHover,onAccent,disabled,disabledText,alternate,hero,heroBorder,eyebrow,danger;
    QColor calendar,todayColumn,grid,todayBadge,todayInk,todayText;
};
class AppTheme final:public QObject {
    Q_OBJECT
public:
    static AppTheme& instance();
    void apply(QString mode);
    QString mode()const{return mode_;}
    bool dark()const{return mode_=="dark";}
    const ThemeColors& colors()const{return colors_;}
    static QColor eventText(QColor background);
signals:
    void changed();
private:
    explicit AppTheme(QObject* parent);
    QString mode_;
    ThemeColors colors_;
};
