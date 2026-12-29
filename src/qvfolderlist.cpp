#include "qvfolderlist.h"
#include "qvfolderbar.h"

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>
#include <QDir>
#include <QStyle>

// Same dark, flat look as the folders header and the overlay Up pill
static const char *const kFolderListStyle =
        "#folderList { background: black; }"
        "#folderList QLabel { color: rgba(255, 255, 255, 140); background: transparent; }"
        "#folderList QListWidget { background: black; color: rgba(255, 255, 255, 210);"
        " border: none; outline: none; }"
        "#folderList QListWidget::item { padding: 6px 10px; border-radius: 5px; }"
        "#folderList QListWidget::item:hover { background: rgba(255, 255, 255, 40); color: white; }"
        "#folderList QListWidget::item:selected { background: rgba(255, 255, 255, 70); color: white; }";

QVFolderList::QVFolderList(QWidget *parent) : QWidget(parent)
{
    setObjectName("folderList");
    setAutoFillBackground(true);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(kFolderListStyle);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // A real breadcrumb, like the strip, but without the subfolder chips since the
    // list below already shows them
    breadcrumb = new QVFolderBar(this);
    breadcrumb->setShowSubfolderChips(false);
    connect(breadcrumb, &QVFolderBar::folderActivated, this, &QVFolderList::folderActivated);
    layout->addWidget(breadcrumb);

    summaryLabel = new QLabel(this);
    summaryLabel->setContentsMargins(12, 6, 12, 2);
    layout->addWidget(summaryLabel);

    listWidget = new QListWidget(this);
    listWidget->setFlow(QListView::LeftToRight);
    listWidget->setWrapping(true);
    listWidget->setResizeMode(QListView::Adjust);
    listWidget->setUniformItemSizes(false);
    listWidget->setIconSize(QSize(32, 32));
    listWidget->setSpacing(4);
    listWidget->setFrameShape(QFrame::NoFrame);
    listWidget->setContentsMargins(8, 2, 8, 8);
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
    breadcrumb->setCurrentPath(dirPath);
    listWidget->clear();

    if (dirPath.isEmpty())
        summaryLabel->setText(tr("Choose a drive"));
    else if (subfolders.isEmpty())
        summaryLabel->setText(tr("No images or subfolders here"));
    else
        summaryLabel->setText(tr("No images here, %n subfolder(s)", "", subfolders.size()));

    if (parentPath != dirPath) {
        auto *upItem = new QListWidgetItem(style()->standardIcon(QStyle::SP_FileDialogToParent),
                                           tr("Up"), listWidget);
        upItem->setData(Qt::UserRole, parentPath);
        upItem->setToolTip(parentPath.isEmpty() ? tr("Computer")
                                                : QDir::toNativeSeparators(parentPath));
    }

    const QIcon folderIcon = style()->standardIcon(QStyle::SP_DirIcon);
    for (const auto &subfolder : subfolders) {
        auto *item = new QListWidgetItem(folderIcon, QVFolderBar::folderDisplayName(subfolder),
                                         listWidget);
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
