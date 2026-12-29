#include "qvfolderlist.h"

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>
#include <QDir>
#include <QFileInfo>
#include <QStyle>
#include <QStorageInfo>

QVFolderList::QVFolderList(QWidget *parent) : QWidget(parent)
{
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(6);

    headerLabel = new QLabel(this);
    headerLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    headerLabel->setWordWrap(true);
    layout->addWidget(headerLabel);

    listWidget = new QListWidget(this);
    listWidget->setFlow(QListView::LeftToRight);
    listWidget->setWrapping(true);
    listWidget->setResizeMode(QListView::Adjust);
    listWidget->setUniformItemSizes(false);
    listWidget->setIconSize(QSize(32, 32));
    listWidget->setSpacing(4);
    listWidget->setFrameShape(QFrame::NoFrame);
    listWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    listWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // Let right-clicks reach the main window's context menu
    listWidget->setContextMenuPolicy(Qt::NoContextMenu);
    connect(listWidget, &QListWidget::itemClicked, this, &QVFolderList::itemChosen);
    connect(listWidget, &QListWidget::itemActivated, this, &QVFolderList::itemChosen);
    layout->addWidget(listWidget, 1);
}

void QVFolderList::setFolder(const QString &dirPath, const QString &parentPath,
                             const QStringList &subfolders)
{
    listWidget->clear();

    const QString shownPath = dirPath.isEmpty() ? tr("Computer") : QDir::toNativeSeparators(dirPath);
    if (dirPath.isEmpty())
        headerLabel->setText(tr("<b>%1</b>").arg(shownPath));
    else if (subfolders.isEmpty())
        headerLabel->setText(tr("<b>%1</b><br>No images or subfolders here").arg(shownPath));
    else
        headerLabel->setText(tr("<b>%1</b><br>No images here, %n subfolder(s)", "", subfolders.size())
                                     .arg(shownPath));

    if (parentPath != dirPath) {
        auto *upItem = new QListWidgetItem(style()->standardIcon(QStyle::SP_FileDialogToParent),
                                           tr("Up"), listWidget);
        upItem->setData(Qt::UserRole, parentPath);
        upItem->setToolTip(parentPath.isEmpty() ? tr("Computer")
                                                : QDir::toNativeSeparators(parentPath));
    }

    const QIcon folderIcon = style()->standardIcon(QStyle::SP_DirIcon);
    for (const auto &subfolder : subfolders) {
        QString name = QFileInfo(subfolder).fileName();
        if (name.isEmpty()) {
            name = QDir::toNativeSeparators(subfolder);
#ifdef Q_OS_WIN
            QStorageInfo storage(subfolder);
            if (!storage.name().isEmpty())
                name = QStringLiteral("%1 (%2)").arg(storage.name(), name);
#endif
        }
        auto *item = new QListWidgetItem(folderIcon, name, listWidget);
        item->setData(Qt::UserRole, subfolder);
        item->setToolTip(QDir::toNativeSeparators(subfolder));
    }

    listWidget->setFocus();
}

void QVFolderList::itemChosen(QListWidgetItem *item)
{
    if (!item)
        return;
    const QString path = item->data(Qt::UserRole).toString();
    // Clear the selection so re-entering the same folder later doesn't look pre-selected
    listWidget->clearSelection();
    emit folderActivated(path);
}
