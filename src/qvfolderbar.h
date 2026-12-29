#ifndef QVFOLDERBAR_H
#define QVFOLDERBAR_H

#include <QWidget>
#include <QString>
#include <QStringList>

class QToolButton;
class QScrollArea;
class QHBoxLayout;
class QMenu;

// A strip shown across the top of the window that lets the user walk the folder
// hierarchy: an "Up" button, a breadcrumb trail for the current folder (each crumb
// has a drop-down listing that level's subfolders) and the current folder's
// subfolders laid out as clickable chips.
class QVFolderBar : public QWidget
{
    Q_OBJECT

public:
    explicit QVFolderBar(QWidget *parent = nullptr);

    // Set the folder the bar describes. An empty path means the list of drives on
    // Windows and the filesystem root elsewhere.
    void setCurrentPath(const QString &dirPath);
    const QString &getCurrentPath() const { return currentPath; }
    bool hasSubfolders() const { return subfoldersPresent; }

    QString parentPath(const QString &dirPath) const;
    QStringList listSubfolders(const QString &dirPath) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    // Emitted when the user picks a folder to navigate into.
    void folderActivated(const QString &dirPath);

protected:
    void wheelEvent(QWheelEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void rebuild();
    void clearRow();
    QToolButton *makeCrumbButton(const QString &text, const QString &path, bool isCurrent);
    QToolButton *makeSubfolderMenuButton(const QString &path);
    QToolButton *makeChipButton(const QString &text, const QString &path);
    void populateSubfolderMenu(QMenu *menu, const QString &path);
    void scrollToCurrentCrumb();
    void collapseOverflowingCrumbs();
    QToolButton *makeCollapsedCrumbButton(const QStringList &names, const QStringList &paths);

    QString currentPath;
    bool subfoldersPresent;

    QToolButton *upButton;
    QScrollArea *scrollArea;
    QWidget *rowWidget;
    QHBoxLayout *rowLayout;
    QToolButton *currentCrumb;
    QList<QWidget *> crumbWidgets; // crumb + arrow pairs, in trail order
    QStringList crumbNames;
    QStringList crumbPaths;
    int lastViewportWidth;
};

#endif // QVFOLDERBAR_H
