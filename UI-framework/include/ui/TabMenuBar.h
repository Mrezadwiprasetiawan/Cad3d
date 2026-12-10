#pragma once

#include <QList>
#include <QPointer>
#include <QString>
#include <QWidget>

class QHBoxLayout;
class QTimer;
class QToolButton;

namespace ui {

class TabMenuBar : public QWidget {
    Q_OBJECT

public:
    struct Item {
        QString id;
        QString label;
    };

    struct Group {
        QString label;
        QList<Item> items;
        QString emptyText;
        int columns = 4;
    };

    explicit TabMenuBar(QWidget* parent = nullptr);
    ~TabMenuBar() override;

    int addTab(const QString& label);
    int addActionTab(const QString& label);
    void setTabLabel(int tab, const QString& label);
    void setGroups(int tab, const QList<Group>& groups);
    int tabCount() const { return buttons_.size(); }

    bool isOpen() const { return !panel_.isNull(); }
    int openTab() const { return isOpen() ? openTab_ : -1; }
    bool isPinned() const { return isOpen() && pinned_; }

    void openMenu(int tab);
    void closeMenu();

    QToolButton* tabButton(int tab) const;
    QWidget* panel() const { return panel_; }

signals:
    void itemActivated(int tab, const QString& id);
    void tabTriggered(int tab);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void open(int tab, bool pinned);
    void buildPanel(int tab);
    void placePanel(int tab);
    void onTabClicked(int tab);
    void scheduleClose();
    void updateChecked();
    int tabOf(const QObject* object) const;
    bool belongsToMenu(const QWidget* widget) const;

    QHBoxLayout* layout_;
    QList<QToolButton*> buttons_;
    QList<QList<Group>> groups_;
    QList<bool> actionTabs_;
    QPointer<QWidget> panel_;
    int openTab_ = -1;
    bool pinned_ = false;
    QTimer* closeTimer_;
};

}  // namespace ui
