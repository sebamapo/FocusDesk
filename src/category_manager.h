#pragma once
#include <QFrame>
class Controller;
class QTableWidget;
class QLabel;
class QComboBox;
class QPushButton;
class CategoryManager final : public QFrame {
    Q_OBJECT
public:
    explicit CategoryManager(Controller& controller,QWidget* parent=nullptr);
private:
    void rebuild();
    void editCategory(qint64 id=0);
    Controller& controller_;
    QTableWidget* table_;
    QLabel* status_;
    QComboBox* apps_;
    QPushButton* assign_;
};
void showCategoryPicker(Controller& controller,QString key,QString name,QWidget* parent);
