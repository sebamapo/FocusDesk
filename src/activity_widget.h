#pragma once
#include "controller.h"
#include <QWidget>
class QChartView;class QTableView;class QStandardItemModel;class QComboBox;class QDateEdit;class QSpinBox;class QLabel;class QPushButton;class QTimer;class HeatmapCanvas;class DayTimeline;
class ActivityWidget final:public QWidget{
    Q_OBJECT
public:
    explicit ActivityWidget(Controller& controller,QWidget* parent=nullptr);
protected:
    void showEvent(QShowEvent*)override;
private:
    void refresh(bool resetPage=false);
    void categoriesChanged();
    void apply(focusdesk::ActivityReport report);
    void charts();
    focusdesk::ReportQuery query()const;
    Controller& c_;
    QComboBox *period_,*category_,*detailMode_;
    QDateEdit* day_;
    QSpinBox* year_;
    QLabel *summary_,*status_,*pageLabel_,*trends_;
    QChartView *categoryChart_,*appsChart_,*trendChart_;
    QTableView *apps_,*details_;
    QStandardItemModel *appModel_,*detailModel_;
    HeatmapCanvas* heatmap_;
    DayTimeline* timeline_;
    QPushButton *export_,*previous_,*next_;
    QTimer* debounce_;
    focusdesk::ActivityReport report_;
    quint64 revision_=0;
    int page_=0;
};
