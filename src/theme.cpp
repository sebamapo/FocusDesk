#include "theme.h"
#include <QApplication>
#include <QMap>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>
#include <QWidget>
#include <cmath>
#include <algorithm>

AppTheme& AppTheme::instance(){static auto theme=new AppTheme(qApp);return *theme;}
AppTheme::AppTheme(QObject* parent):QObject(parent){qApp->setStyle(QStyleFactory::create("Fusion"));apply("light");}
QColor AppTheme::eventText(QColor background){
    auto channel=[](double v){return v<=0.04045?v/12.92:std::pow((v+0.055)/1.055,2.4);};
    double luminance=0.2126*channel(background.redF())+0.7152*channel(background.greenF())+0.0722*channel(background.blueF());
    return (luminance+0.05)/0.05>=1.05/(luminance+0.05)?QColor(Qt::black):QColor(Qt::white);
}
void AppTheme::apply(QString mode){
    mode_=mode=="dark"?"dark":"light";
    if(dark())colors_={
        QColor("#12181d"),QColor("#1c242b"),QColor("#172027"),QColor("#e7edf2"),QColor("#a7b5c0"),QColor("#3b4853"),QColor("#293640"),QColor("#29473c"),QColor("#b9f0d8"),
        QColor("#91d5b6"),QColor("#afe6cc"),QColor("#102d21"),QColor("#222c34"),QColor("#82939f"),QColor("#172127"),QColor("#20392e"),QColor("#355a47"),QColor("#a4d5b9"),QColor("#ffaba2"),
        QColor("#151d23"),QColor("#1d2a35"),QColor("#3b4650"),QColor("#abc7ff"),QColor("#17376e"),QColor("#b2ceff")};
    else colors_={
        QColor("#f5f7f5"),QColor("#ffffff"),QColor("#ffffff"),QColor("#192b25"),QColor("#596c62"),QColor("#d5ded7"),QColor("#edf3ed"),QColor("#e0eee4"),QColor("#14533d"),
        QColor("#16634d"),QColor("#104e3c"),QColor("#ffffff"),QColor("#edf1ed"),QColor("#738379"),QColor("#f7faf6"),QColor("#e6efdc"),QColor("#cfdfc4"),QColor("#486e53"),QColor("#a03229"),
        QColor("#ffffff"),QColor("#edf4ff"),QColor("#d6dfe9"),QColor("#c4d8ff"),QColor("#17376e"),QColor("#21569e")};
    const auto& c=colors_;QPalette p;
    p.setColor(QPalette::Window,c.background);p.setColor(QPalette::WindowText,c.text);p.setColor(QPalette::Base,c.input);p.setColor(QPalette::AlternateBase,c.alternate);
    p.setColor(QPalette::Text,c.text);p.setColor(QPalette::Button,c.surface);p.setColor(QPalette::ButtonText,c.text);p.setColor(QPalette::Highlight,c.selection);p.setColor(QPalette::HighlightedText,c.selectionText);
    p.setColor(QPalette::ToolTipBase,c.surface);p.setColor(QPalette::ToolTipText,c.text);p.setColor(QPalette::PlaceholderText,c.muted);p.setColor(QPalette::Link,c.accent);
    for(auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText,QPalette::PlaceholderText})p.setColor(QPalette::Disabled,role,c.disabledText);
    p.setColor(QPalette::Disabled,QPalette::Base,c.disabled);p.setColor(QPalette::Disabled,QPalette::Button,c.disabled);
    qApp->setPalette(p);qApp->styleHints()->setColorScheme(dark()?Qt::ColorScheme::Dark:Qt::ColorScheme::Light);
    QString css=R"(
      QWidget{color:@TEXT;font-family:'Segoe UI';font-size:14px;}
      QMainWindow,QDialog,QWidget#shell,QWidget#calendarRoot,QWidget#taskEditorBody{background:@BG;}
      QLabel{background:transparent;} QLabel#brand{font-size:25px;font-weight:700;}
      QLabel#pageTitle{font-size:29px;font-weight:700;} QLabel#sectionTitle{font-size:19px;font-weight:600;}
      QLabel#muted{color:@MUTED;} QLabel#eyebrow{color:@EYEBROW;font-size:12px;font-weight:700;}
      QLabel#metric{font-size:28px;font-weight:600;} QLabel#timer{font-size:68px;font-weight:600;color:@ACCENT;}
      QLabel#weekTitle{font-size:22px;color:@TEXT;} QLabel#taskTitle{font-size:18px;font-weight:600;}
      QTabWidget::pane{border:0;background:@SURFACE;}
        QTabBar::tab{background:@HOVER;color:@MUTED;border:1px solid @BORDER;border-radius:6px;padding:10px 14px;margin:4px 3px;}
        QTabBar::tab:selected{background:@SELECTION;color:@TEXT;border:1px solid @ACCENT;}
        QTabBar::tab:hover{background:@HERO;color:@TEXT;}
        QFrame#sidebar{background:@SURFACE;border-right:1px solid @BORDER;}
      QFrame#card{background:@SURFACE;border:1px solid @BORDER;border-radius:14px;}
      QFrame#hero{background:@HERO;border:1px solid @HEROBORDER;border-radius:16px;}
      QFrame#taskPanel{background:@SURFACE;border-left:1px solid @BORDER;}
      QListWidget{background:transparent;border:0;outline:0;}
      QListWidget::item{padding:9px 6px;min-height:28px;border-radius:7px;}
      QListWidget::item:selected{background:@SELECTION;color:@SELECTIONTEXT;}
      QListWidget::item:hover{background:@HOVER;}
      QListWidget#navigation::item{padding-left:16px;min-height:28px;margin:3px 0;color:@MUTED;}
      QListWidget#navigation::item:selected{background:@SELECTION;color:@SELECTIONTEXT;font-weight:600;}
      QPushButton{background:@SURFACE;border:1px solid @BORDER;border-radius:8px;padding:7px 14px;font-weight:600;}
      QPushButton:hover{background:@HOVER;} QPushButton:pressed{background:@SELECTION;}
      QPushButton:disabled{background:@DISABLED;color:@DISABLEDTEXT;border-color:@BORDER;}
      QPushButton#primary,QPushButton#newBlock{background:@ACCENT;color:@ONACCENT;border:0;}
      QPushButton#primary:hover,QPushButton#newBlock:hover{background:@ACCENTHOVER;}
      QPushButton#primary:disabled,QPushButton#newBlock:disabled{background:@DISABLED;color:@DISABLEDTEXT;}
      QPushButton#danger{color:@DANGER;} QPushButton#danger:disabled{color:@DISABLEDTEXT;}
      QLineEdit,QTextEdit,QPlainTextEdit,QComboBox,QSpinBox,QDateTimeEdit,QDateEdit{background:@INPUT;color:@TEXT;border:1px solid @BORDER;border-radius:7px;padding:8px;selection-background-color:@SELECTION;selection-color:@SELECTIONTEXT;}
      QLineEdit:disabled,QTextEdit:disabled,QComboBox:disabled,QSpinBox:disabled,QDateTimeEdit:disabled,QDateEdit:disabled{background:@DISABLED;color:@DISABLEDTEXT;}
      QLineEdit:focus,QTextEdit:focus,QComboBox:focus,QSpinBox:focus,QDateTimeEdit:focus,QDateEdit:focus{border:1px solid @ACCENT;}
      QComboBox QAbstractItemView{background:@SURFACE;color:@TEXT;selection-background-color:@SELECTION;selection-color:@SELECTIONTEXT;}
      QCheckBox,QRadioButton{spacing:8px;padding:4px 0;}
      QCheckBox:disabled,QRadioButton:disabled{color:@DISABLEDTEXT;}
      QTableWidget{background:@SURFACE;alternate-background-color:@ALTERNATE;border:1px solid @BORDER;border-radius:10px;selection-background-color:@SELECTION;selection-color:@SELECTIONTEXT;gridline-color:@BORDER;}
      QHeaderView::section{background:@HOVER;color:@MUTED;border:0;padding:12px 8px;font-weight:600;}
      QProgressBar{background:@DISABLED;border:0;border-radius:4px;max-height:8px;min-height:8px;}
      QProgressBar::chunk{background:@ACCENT;border-radius:4px;}
      QScrollArea,QWidget#qt_scrollarea_viewport{background:@BG;border:0;}
      QScrollBar:vertical{background:@BG;width:11px;} QScrollBar::handle:vertical{background:@BORDER;border-radius:4px;min-height:30px;}
      QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;} QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:@BG;}
      QScrollBar:horizontal{background:@BG;height:11px;} QScrollBar::handle:horizontal{background:@BORDER;border-radius:4px;min-width:30px;}
      QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal{width:0;}
      QMenu{background:@SURFACE;color:@TEXT;border:1px solid @BORDER;padding:6px;}
      QMenu::item{padding:8px 20px;} QMenu::item:selected{background:@SELECTION;color:@SELECTIONTEXT;}
      QMenu::separator{height:1px;background:@BORDER;margin:5px;}
      QToolTip{background:@SURFACE;color:@TEXT;border:1px solid @BORDER;padding:5px;}
      QCalendarWidget QWidget{background:@SURFACE;color:@TEXT;}
      QCalendarWidget QAbstractItemView{background:@INPUT;color:@TEXT;selection-background-color:@SELECTION;selection-color:@SELECTIONTEXT;}
      QGroupBox{border:1px solid @BORDER;border-radius:7px;margin-top:12px;padding-top:10px;}
    )";
    QMap<QString,QColor> tokens={{"BG",c.background},{"SURFACE",c.surface},{"INPUT",c.input},{"TEXT",c.text},{"MUTED",c.muted},{"BORDER",c.border},{"HOVER",c.hover},{"SELECTION",c.selection},{"SELECTIONTEXT",c.selectionText},{"ACCENT",c.accent},{"ACCENTHOVER",c.accentHover},{"ONACCENT",c.onAccent},{"DISABLED",c.disabled},{"DISABLEDTEXT",c.disabledText},{"ALTERNATE",c.alternate},{"HERO",c.hero},{"HEROBORDER",c.heroBorder},{"EYEBROW",c.eyebrow},{"DANGER",c.danger}};
    // Replace long names first (ACCENTHOVER before ACCENT, for example).
    auto keys=tokens.keys();std::sort(keys.begin(),keys.end(),[](const auto& a,const auto& b){return a.size()>b.size();});
    for(const auto& key:keys)css.replace("@"+key,tokens.value(key).name());
    qApp->setStyleSheet(css);for(auto widget:QApplication::allWidgets())widget->update();emit changed();
}
