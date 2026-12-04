#include "week_view.h"
#include <QScrollArea>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSignalSpy>
#include <QtTest>

static QJsonObject fixtureEvent(QDate date,QTime start,QDate endDate,QTime end,bool editable=false){return {{"id","fixture"},{"summary","Test event"},{"editable",editable},{"start",QJsonObject{{"dateTime",QDateTime(date,start).toString(Qt::ISODate)}}},{"end",QJsonObject{{"dateTime",QDateTime(endDate,end).toString(Qt::ISODate)}}}};}
class WeekTests final:public QObject {
    Q_OBJECT
private slots:
    void weekAndDateOnlyTasks(){QCOMPARE(week::monday(QDate(2026,10,28)),QDate(2026,10,26));QCOMPARE(week::monday(QDate(2026,11,1)),QDate(2026,10,26));QCOMPARE(week::taskDate({{"due","2026-10-28T00:00:00.000Z"}}),QDate(2026,10,28));QVERIFY(!week::taskDate({}).isValid());}
    void overlapAndTouchingBoundaries(){
        QDate date(2026,10,26);auto blocks=week::layout(date,QJsonArray{fixtureEvent(date,QTime(9,0),date,QTime(10,0)),fixtureEvent(date,QTime(9,30),date,QTime(11,0)),fixtureEvent(date,QTime(10,0),date,QTime(10,30))});
        QCOMPARE(blocks.size(),3);for(const auto& b:blocks)QCOMPARE(b.columns,2);QCOMPARE(blocks[0].column,0);QCOMPARE(blocks[1].column,1);QCOMPARE(blocks[2].column,0);
        auto separate=week::layout(date,QJsonArray{fixtureEvent(date,QTime(9,0),date,QTime(10,0)),fixtureEvent(date,QTime(10,0),date,QTime(11,0))});QCOMPARE(separate[0].columns,1);QCOMPARE(separate[1].columns,1);
    }
    void midnightClippingAndAllDay(){
        QDate date(2026,10,26);auto blocks=week::layout(date,QJsonArray{fixtureEvent(date,QTime(23,0),date.addDays(1),QTime(1,0)),QJsonObject{{"start",QJsonObject{{"date","2026-10-26"}}},{"end",QJsonObject{{"date","2026-10-27"}}}}});
        QCOMPARE(blocks.size(),2);QCOMPARE(blocks[0].day,0);QCOMPARE(blocks[0].start,1380);QCOMPARE(blocks[0].end,1440);QCOMPARE(blocks[1].day,1);QCOMPARE(blocks[1].start,0);QCOMPARE(blocks[1].end,60);
        QVERIFY(week::layout(date,QJsonArray{fixtureEvent(date.addDays(-2),QTime(9,0),date.addDays(-2),QTime(10,0))}).isEmpty());
    }
    void gridClickCreatesSnappedSlot(){
        WeekView view;view.resize(1000,640);view.setWeek(QDate(2026,10,26));view.show();QTest::qWait(30);auto area=view.findChild<QScrollArea*>();QVERIFY(area);area->verticalScrollBar()->setValue(0);auto canvas=area->widget();QVERIFY(canvas);QSignalSpy slotSpy(&view,&WeekView::slotRequested);
        int column=(canvas->width()-54)/7;QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,QPoint(54+column+column/2,72));QCOMPARE(slotSpy.size(),1);auto date=slotSpy.first()[0].toDateTime();QCOMPARE(date.date(),QDate(2026,10,27));QCOMPARE(date.time(),QTime(1,30));QCOMPARE(slotSpy.first()[1].toInt(),30);
    }
    void readOnlyEventCannotMove(){
        WeekView view;view.resize(1000,640);QDate date(2026,10,26);view.setWeek(date);view.setData(QJsonArray{fixtureEvent(date,QTime(1,0),date,QTime(2,0))},{},{});view.show();QTest::qWait(30);auto area=view.findChild<QScrollArea*>();area->verticalScrollBar()->setValue(0);auto canvas=area->widget();canvas->grab();QSignalSpy moved(&view,&WeekView::eventMoved);
        QTest::mousePress(canvas,Qt::LeftButton,Qt::NoModifier,QPoint(85,65));QTest::mouseMove(canvas,QPoint(230,150));QTest::mouseRelease(canvas,Qt::LeftButton,Qt::NoModifier,QPoint(230,150));QCOMPARE(moved.size(),0);
    }
    void ownedEventDragAndResize(){
        WeekView view;view.resize(1000,640);QDate date(2026,10,26);view.setWeek(date);view.setData(QJsonArray{fixtureEvent(date,QTime(1,0),date,QTime(2,0),true)},{},{});view.show();QTest::qWait(30);auto area=view.findChild<QScrollArea*>();area->verticalScrollBar()->setValue(0);auto canvas=area->widget();canvas->grab();QSignalSpy moved(&view,&WeekView::eventMoved);
        auto drag=[canvas](QPoint a,QPoint b){QTest::mousePress(canvas,Qt::LeftButton,Qt::NoModifier,a);QMouseEvent move(QEvent::MouseMove,QPointF(b),QPointF(canvas->mapToGlobal(b)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(canvas,&move);QTest::mouseRelease(canvas,Qt::LeftButton,Qt::NoModifier,b);};
        int column=(canvas->width()-54)/7;drag(QPoint(85,65),QPoint(85+column,113));QCOMPARE(moved.size(),1);QCOMPARE(moved[0][1].toDateTime().date(),date.addDays(1));QCOMPARE(moved[0][1].toDateTime().time(),QTime(2,0));QCOMPARE(moved[0][2].toDateTime().time(),QTime(3,0));
        canvas->grab();drag(QPoint(85,93),QPoint(85,144));QCOMPARE(moved.size(),2);QCOMPARE(moved[1][1].toDateTime().time(),QTime(1,0));QCOMPARE(moved[1][2].toDateTime().time(),QTime(3,0));
    }
};
QTEST_MAIN(WeekTests)
#include "week_tests.moc"
