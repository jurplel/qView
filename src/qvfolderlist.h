#ifndef QVFOLDERLIST_H
#define QVFOLDERLIST_H

#include <QWidget>
#include <QString>

class QLabel;
class QListWidget;
class QListWidgetItem;

// A full-size folder browser shown in place of the image when the user navigates
// into a folder that has no images to display. Lists the parent folder and every
// subfolder so navigation can continue until a folder with images is reached.
class QVFolderList : public QWidget
{
    Q_OBJECT

public:
    explicit QVFolderList(QWidget *parent = nullptr);

    // Populate for a folder. An empty path means the list of drives on Windows and
    // the filesystem root elsewhere. parentPath is the folder that "Up" leads to, or
    // the same as dirPath when there is none. subfolders are absolute paths.
    void setFolder(const QString &dirPath, const QString &parentPath,
                   const QStringList &subfolders);

signals:
    void folderActivated(const QString &dirPath);

private:
    void itemChosen(QListWidgetItem *item);

    QLabel *headerLabel;
    QListWidget *listWidget;
};

#endif // QVFOLDERLIST_H
