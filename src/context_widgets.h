#pragma once
#include <QFrame>
#include <QPointer>
#include <QSet>
#include "controller.h"
class QTableWidget;class QLabel;class QDialog;
class ContextSettings final:public QFrame{
    Q_OBJECT
public:explicit ContextSettings(Controller& controller,QWidget* parent=nullptr);
private:void rebuild();void editRule(qint64 id=0);Controller& c_;QTableWidget* rules_;QLabel* status_;
};
class CaptureDialogs final:public QObject{
    Q_OBJECT
public:CaptureDialogs(Controller& controller,QWidget* window);
private:void pump();void idle(focusdesk::IdleBlock block);void deep(focusdesk::Session session);Controller& c_;QWidget* window_;QPointer<QDialog> active_;QVector<focusdesk::IdleBlock> idle_;QVector<focusdesk::Session> deep_;QSet<QString> idleIds_,deepIds_;
};
