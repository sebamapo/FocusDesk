#include "category_manager.h"
#include "controller.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
QLabel* caption(QString text){auto label=new QLabel(text);label->setTextFormat(Qt::PlainText);label->setWordWrap(true);return label;}
}
CategoryManager::CategoryManager(Controller& controller,QWidget* parent):QFrame(parent),controller_(controller){
    setObjectName("card");auto layout=new QVBoxLayout(this);layout->setContentsMargins(25,20,25,20);layout->setSpacing(12);
    auto heading=caption("Category Management");heading->setObjectName("sectionTitle");layout->addWidget(heading);
    auto note=caption("Strict Mode uses these attributes and title rules. Configure it in the context panel; it protects from the start or after your chosen preparation period. Productive categories count toward the yearly heatmap and daily goal.");note->setObjectName("muted");layout->addWidget(note);
    table_=new QTableWidget(0,5);table_->setObjectName("categoryTable");table_->setHorizontalHeaderLabels({"Category","Focus Mode","Productive","Edit","Delete"});table_->verticalHeader()->hide();table_->setShowGrid(false);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);table_->setSelectionMode(QAbstractItemView::NoSelection);
    table_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);table_->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Fixed);table_->setColumnWidth(1,330);table_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Fixed);table_->setColumnWidth(2,115);table_->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Fixed);table_->setColumnWidth(3,100);table_->verticalHeader()->setDefaultSectionSize(48);layout->addWidget(table_);
    auto create=new QPushButton("Create New Category");create->setObjectName("createCategory");create->setMinimumHeight(38);layout->addWidget(create);create->setEnabled(controller_.ready());
    table_->horizontalHeader()->setSectionResizeMode(4,QHeaderView::Fixed);table_->setColumnWidth(4,100);
    QObject::connect(create,&QPushButton::clicked,this,[this]{editCategory();});connect(&controller_,&Controller::storageReady,create,[create]{create->setEnabled(true);});
    layout->addWidget(caption("Assign applications by editing the category cell in the lower Activity tables."));
    status_=caption("");status_->setObjectName("muted");status_->hide();layout->addWidget(status_);
    QObject::connect(&controller_,&Controller::rulesChanged,this,[this]{status_->hide();rebuild();});
    QObject::connect(&controller_,&Controller::ruleError,this,[this](QString error){rebuild();status_->setText(error);status_->show();});rebuild();
}
void CategoryManager::rebuild(){

    const auto categories=controller_.rules().categories;table_->setRowCount(0);table_->setRowCount(categories.size());table_->setFixedHeight(qMin(290,55+categories.size()*48));
    for(int row=0;row<categories.size();++row){
        const auto category=categories[row];auto name=new QTableWidgetItem(category.name);name->setData(Qt::UserRole,category.id);name->setToolTip(category.name);table_->setItem(row,0,name);
        auto toggle=new QCheckBox("Restrict during Focus Mode");toggle->setObjectName("categoryRestriction_"+QString::number(category.id));toggle->setChecked(category.isRestricted);table_->setCellWidget(row,1,toggle);
        QObject::connect(toggle,&QCheckBox::toggled,this,[this,category,toggle](bool restricted){toggle->setEnabled(false);controller_.saveCategory(category.id,category.name,restricted);});
        auto productive=new QCheckBox("Productive");productive->setChecked(category.isProductive);table_->setCellWidget(row,2,productive);connect(productive,&QCheckBox::toggled,this,[this,category,productive](bool on){productive->setEnabled(false);controller_.saveCategoryDetails(category.id,category.name,category.isRestricted,on);});
        auto rename=new QPushButton("Rename");rename->setObjectName("renameCategory_"+QString::number(category.id));table_->setCellWidget(row,3,rename);connect(rename,&QPushButton::clicked,this,[this,category]{editCategory(category.id);});
        auto remove=new QPushButton("Delete");remove->setObjectName("deleteCategory_"+QString::number(category.id));remove->setEnabled(category.id>3);remove->setToolTip(category.id<=3?"Core categories are required by FocusDesk.":"Delete this category and move its assignments to Neutral.");table_->setCellWidget(row,4,remove);
        connect(remove,&QPushButton::clicked,this,[this,category]{
            QString fallback="Neutral";for(const auto& item:controller_.rules().categories)if(item.id==2)fallback=item.name;
            auto answer=QMessageBox::question(this,"Delete category",QString("Delete \"%1\"?\n\nApps, title rules and recorded activity in this category will move to \"%2\". Activity history will be kept.").arg(category.name,fallback),QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel);
            if(answer==QMessageBox::Yes)controller_.deleteCategory(category.id);
        });
    }
}
void CategoryManager::editCategory(qint64 id){
    QDialog dialog(this);dialog.setWindowTitle(id?"Edit category":"Create New Category");dialog.setMinimumWidth(460);auto layout=new QVBoxLayout(&dialog);
    layout->addWidget(caption("Category name"));auto name=new QLineEdit;name->setObjectName("categoryName");name->setMaxLength(80);name->setPlaceholderText("Reading, Design, Social Media…");layout->addWidget(name);
    auto restricted=new QCheckBox("Restrict during Focus Mode");restricted->setObjectName("categoryRestricted");layout->addWidget(restricted);
    auto productive=new QCheckBox("Counts as productive time");productive->setObjectName("categoryProductive");layout->addWidget(productive);
    for(const auto& category:controller_.rules().categories)if(category.id==id){name->setText(category.name);restricted->setChecked(category.isRestricted);productive->setChecked(category.isProductive);}
    auto error=caption("");error->setObjectName("categoryError");layout->addWidget(error);auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);layout->addWidget(buttons);auto save=buttons->button(QDialogButtonBox::Save);save->setEnabled(!name->text().trimmed().isEmpty());bool pending=false;
    QObject::connect(name,&QLineEdit::textChanged,&dialog,[&]{save->setEnabled(!pending&&!name->text().trimmed().isEmpty());});
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{pending=true;save->setEnabled(false);name->setEnabled(false);restricted->setEnabled(false);controller_.saveCategoryDetails(id,name->text(),restricted->isChecked(),productive->isChecked());});
    QObject::connect(&controller_,&Controller::categorySaved,&dialog,[&](qint64 saved){if(pending&&(id==0||saved==id))dialog.accept();});
    QObject::connect(&controller_,&Controller::ruleError,&dialog,[&](QString message){if(!pending)return;pending=false;error->setText(message);name->setEnabled(true);restricted->setEnabled(true);save->setEnabled(!name->text().trimmed().isEmpty());});
    name->setFocus();dialog.exec();
}
void showCategoryPicker(Controller& controller,QString key,QString name,QWidget* parent){
    if(!controller.ready())return;
    QDialog dialog(parent);dialog.setWindowTitle("App category");dialog.setMinimumWidth(480);auto layout=new QVBoxLayout(&dialog);layout->addWidget(caption("Choose a category for "+name));auto path=caption(key);path->setObjectName("muted");layout->addWidget(path);
    auto choices=new QComboBox;choices->setObjectName("appCategoryPicker");choices->addItem("Uncategorized · Allowed",qint64(0));for(const auto& category:controller.rules().categories)choices->addItem(category.name+(category.isRestricted?" · Restricted":" · Allowed"),category.id);
    for(const auto& rule:controller.rules().apps)if(rule.key==key)choices->setCurrentIndex(choices->findData(rule.categoryId));layout->addWidget(choices);layout->addWidget(caption("Applies immediately to Focus Mode and to the category shown for recorded activity."));
    auto error=caption("");layout->addWidget(error);auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);layout->addWidget(buttons);bool pending=false;qint64 selected=0;
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{pending=true;selected=choices->currentData().toLongLong();choices->setEnabled(false);buttons->button(QDialogButtonBox::Save)->setEnabled(false);controller.assignCategory(key,name,selected);});
    QObject::connect(&controller,&Controller::rulesChanged,&dialog,[&]{if(!pending)return;qint64 saved=0;for(const auto& rule:controller.rules().apps)if(rule.key==key)saved=rule.categoryId;if(saved==selected)dialog.accept();});
    QObject::connect(&controller,&Controller::ruleError,&dialog,[&](QString message){if(!pending)return;pending=false;error->setText(message);choices->setEnabled(true);buttons->button(QDialogButtonBox::Save)->setEnabled(true);});dialog.exec();
}

