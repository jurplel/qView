#include "qvfolderbar.h"
#include "qvapplication.h"
#include "settingsmanager.h"

#include <QToolButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QHBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QMenu>
#include <QDir>
#include <QFileInfo>
#include <QStyle>
#include <QWheelEvent>
#include <QCollator>
#include <QTimer>
#include <QStorageInfo>

QVFolderBar::QVFolderBar(QWidget *parent)
    : QWidget(parent), subfoldersPresent(false), upButton(nullptr), scrollArea(nullptr), rowWidget(nullptr),
      rowLayout(nullptr), currentCrumb(nullptr), lastViewportWidth(0)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Window);

    auto *outerLayout = new QHBoxLayout(this);
    outerLayout->setContentsMargins(2, 1, 2, 1);
    outerLayout->setSpacing(2);

    upButton = new QToolButton(this);
    upButton->setAutoRaise(true);
    upButton->setIcon(style()->standardIcon(QStyle::SP_FileDialogToParent));
    upButton->setText(tr("Up"));
    upButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    upButton->setToolTip(tr("Go to the parent folder"));
    upButton->setFocusPolicy(Qt::NoFocus);
    connect(upButton, &QToolButton::clicked, this, [this]() {
        const QString parent = parentPath(currentPath);
        if (parent != currentPath)
            emit folderActivated(parent);
    });
    outerLayout->addWidget(upButton);

    auto *separator = new QFrame(this);
    separator->setFrameShape(QFrame::VLine);
    separator->setFrameShadow(QFrame::Sunken);
    outerLayout->addWidget(separator);

    scrollArea = new QScrollArea(this);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setWidgetResizable(true);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    scrollArea->setFocusPolicy(Qt::NoFocus);
    scrollArea->viewport()->installEventFilter(this);

    rowWidget = new QWidget(scrollArea);
    rowLayout = new QHBoxLayout(rowWidget);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(0);
    scrollArea->setWidget(rowWidget);
    outerLayout->addWidget(scrollArea, 1);

    setCurrentPath(QString());
}

QSize QVFolderBar::sizeHint() const
{
    const int rowHeight = qMax(upButton->sizeHint().height(), rowWidget->sizeHint().height());
    const auto margins = contentsMargins();
    return QSize(QWidget::sizeHint().width(), rowHeight + margins.top() + margins.bottom() + 2);
}

QSize QVFolderBar::minimumSizeHint() const
{
    return QSize(upButton->minimumSizeHint().width() * 3, sizeHint().height());
}

QString QVFolderBar::parentPath(const QString &dirPath) const
{
    if (dirPath.isEmpty())
        return dirPath;

    QDir dir(dirPath);
    if (dir.isRoot()) {
#ifdef Q_OS_WIN
        // From a drive root, go to the list of drives
        return QString();
#else
        return dirPath;
#endif
    }
    if (!dir.cdUp())
        return dirPath;
    return dir.absolutePath();
}

QStringList QVFolderBar::listSubfolders(const QString &dirPath) const
{
    QStringList result;

    if (dirPath.isEmpty()) {
#ifdef Q_OS_WIN
        const auto drives = QDir::drives();
        for (const auto &drive : drives)
            result << drive.absoluteFilePath();
        return result;
#else
        return listSubfolders(QDir::rootPath());
#endif
    }

    QDir dir(dirPath);
    QDir::Filters filters = QDir::Dirs | QDir::NoDotAndDotDot;
    if (!qvApp->getSettingsManager().getBool(SettingsManager::Setting::SkipHidden))
        filters |= QDir::Hidden;

    QStringList names = dir.entryList(filters, QDir::NoSort);

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(names.begin(), names.end(),
              [&collator](const QString &a, const QString &b) { return collator.compare(a, b) < 0; });

    for (const auto &name : qAsConst(names))
        result << dir.absoluteFilePath(name);
    return result;
}

void QVFolderBar::setCurrentPath(const QString &dirPath)
{
    QString cleaned = dirPath;
    if (!cleaned.isEmpty()) {
        cleaned = QDir(cleaned).absolutePath();
        // Keep drive roots like "C:/" intact but strip trailing slashes elsewhere
        while (cleaned.length() > 1 && cleaned.endsWith('/') && !QDir(cleaned).isRoot())
            cleaned.chop(1);
    }

    currentPath = cleaned;
    rebuild();
}

void QVFolderBar::clearRow()
{
    currentCrumb = nullptr;
    crumbWidgets.clear();
    crumbNames.clear();
    crumbPaths.clear();
    while (QLayoutItem *item = rowLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
}

QToolButton *QVFolderBar::makeCrumbButton(const QString &text, const QString &path,
                                          bool isCurrent)
{
    auto *button = new QToolButton(rowWidget);
    button->setAutoRaise(true);
    button->setText(text);
    button->setToolTip(path.isEmpty() ? tr("Computer") : QDir::toNativeSeparators(path));
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    if (isCurrent) {
        QFont font = button->font();
        font.setBold(true);
        button->setFont(font);
        button->setDown(false);
    }
    connect(button, &QToolButton::clicked, this, [this, path]() {
        if (path != currentPath)
            emit folderActivated(path);
    });
    return button;
}

QToolButton *QVFolderBar::makeSubfolderMenuButton(const QString &path)
{
    auto *button = new QToolButton(rowWidget);
    button->setAutoRaise(true);
    button->setArrowType(Qt::RightArrow);
    button->setPopupMode(QToolButton::InstantPopup);
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolTip(tr("Show subfolders"));
    // Hide the extra menu indicator; the arrow itself is the affordance
    button->setStyleSheet("QToolButton::menu-indicator { image: none; }");

    auto *menu = new QMenu(button);
    connect(menu, &QMenu::aboutToShow, this, [this, menu, path]() {
        menu->clear();
        populateSubfolderMenu(menu, path);
    });
    button->setMenu(menu);
    return button;
}

void QVFolderBar::populateSubfolderMenu(QMenu *menu, const QString &path)
{
    const QStringList subfolders = listSubfolders(path);
    if (subfolders.isEmpty()) {
        auto *emptyAction = menu->addAction(tr("No subfolders"));
        emptyAction->setEnabled(false);
        return;
    }

    const QIcon folderIcon = style()->standardIcon(QStyle::SP_DirIcon);
    for (const auto &subfolder : subfolders) {
        QString name = QFileInfo(subfolder).fileName();
        if (name.isEmpty())
            name = QDir::toNativeSeparators(subfolder);
        auto *action = menu->addAction(folderIcon, name);
        action->setCheckable(true);
        action->setChecked(currentPath.startsWith(subfolder, Qt::CaseInsensitive)
                           && (currentPath.length() == subfolder.length()
                               || QDir(subfolder).isRoot()
                               || currentPath.at(subfolder.length()) == '/'));
        connect(action, &QAction::triggered, this,
                [this, subfolder]() { emit folderActivated(subfolder); });
    }
}

QToolButton *QVFolderBar::makeChipButton(const QString &text, const QString &path)
{
    auto *button = new QToolButton(rowWidget);
    button->setAutoRaise(true);
    button->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
    button->setText(text);
    button->setToolTip(QDir::toNativeSeparators(path));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setFocusPolicy(Qt::NoFocus);
    connect(button, &QToolButton::clicked, this, [this, path]() { emit folderActivated(path); });
    return button;
}

void QVFolderBar::rebuild()
{
    clearRow();

    upButton->setEnabled(parentPath(currentPath) != currentPath);

    // Breadcrumb trail
    QStringList segmentPaths;
    QStringList segmentNames;

    if (currentPath.isEmpty()) {
        segmentPaths << QString();
        segmentNames << tr("Computer");
    } else {
#ifdef Q_OS_WIN
        segmentPaths << QString();
        segmentNames << tr("Computer");
#endif
        QString accumulated;
        QStringList parts = currentPath.split('/');
        parts.removeAll(QString());
#ifndef Q_OS_WIN
        segmentPaths << QStringLiteral("/");
        segmentNames << QStringLiteral("/");
        accumulated = QStringLiteral("/");
#endif
        for (int i = 0; i < parts.size(); ++i) {
            const QString &part = parts.at(i);
            if (accumulated.isEmpty())
                accumulated = part + '/';
            else if (accumulated.endsWith('/'))
                accumulated += part;
            else
                accumulated += '/' + part;

            QString displayName = part;
#ifdef Q_OS_WIN
            if (i == 0) {
                // Show the volume label alongside the drive letter where available
                QStorageInfo storage(accumulated);
                const QString label = storage.name();
                displayName = label.isEmpty() ? part : QStringLiteral("%1 (%2)").arg(label, part);
            }
#endif
            segmentPaths << (QDir(accumulated).isRoot() ? QDir(accumulated).absolutePath()
                                                        : accumulated);
            segmentNames << displayName;
        }
    }

    crumbNames = segmentNames;
    crumbPaths = segmentPaths;
    for (int i = 0; i < segmentPaths.size(); ++i) {
        const bool isCurrent = (i == segmentPaths.size() - 1);
        auto *crumb = makeCrumbButton(segmentNames.at(i), segmentPaths.at(i), isCurrent);
        rowLayout->addWidget(crumb);
        if (isCurrent)
            currentCrumb = crumb;
        auto *arrow = makeSubfolderMenuButton(segmentPaths.at(i));
        rowLayout->addWidget(arrow);
        crumbWidgets << crumb << arrow;
    }

    // Separator between the trail and the subfolder chips
    auto *separator = new QFrame(rowWidget);
    separator->setFrameShape(QFrame::VLine);
    separator->setFrameShadow(QFrame::Sunken);
    rowLayout->addSpacing(4);
    rowLayout->addWidget(separator);
    rowLayout->addSpacing(4);

    // Subfolders of the current folder
    const QStringList subfolders = listSubfolders(currentPath);
    subfoldersPresent = !subfolders.isEmpty();
    if (subfolders.isEmpty()) {
        auto *label = new QLabel(tr("No subfolders"), rowWidget);
        label->setEnabled(false);
        label->setContentsMargins(4, 0, 4, 0);
        rowLayout->addWidget(label);
    } else {
        for (const auto &subfolder : subfolders) {
            QString name = QFileInfo(subfolder).fileName();
            if (name.isEmpty()) {
                // Drive roots have no file name; show the native form, e.g. "C:\"
                name = QDir::toNativeSeparators(subfolder);
#ifdef Q_OS_WIN
                QStorageInfo storage(subfolder);
                if (!storage.name().isEmpty())
                    name = QStringLiteral("%1 (%2)").arg(storage.name(), name);
#endif
            }
            rowLayout->addWidget(makeChipButton(name, subfolder));
        }
    }

    rowLayout->addStretch(1);

    // Widgets added to an already-visible parent are only shown by a queued call, and the
    // layout treats them as empty until then; show them now so measuring below is accurate
    for (int i = 0; i < rowLayout->count(); ++i) {
        if (QWidget *w = rowLayout->itemAt(i)->widget())
            w->show();
    }

    collapseOverflowingCrumbs();

    updateGeometry();
    // Scroll once the new widgets have been laid out
    QTimer::singleShot(0, this, &QVFolderBar::scrollToCurrentCrumb);
}

QToolButton *QVFolderBar::makeCollapsedCrumbButton(const QStringList &names,
                                                   const QStringList &paths)
{
    auto *button = new QToolButton(rowWidget);
    button->setAutoRaise(true);
    button->setText(QStringLiteral("\u00AB"));
    button->setPopupMode(QToolButton::InstantPopup);
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolTip(tr("Show parent folders"));
    button->setStyleSheet("QToolButton::menu-indicator { image: none; }");

    auto *menu = new QMenu(button);
    const QIcon folderIcon = style()->standardIcon(QStyle::SP_DirIcon);
    // Deepest ancestor first, like Explorer
    for (int i = names.size() - 1; i >= 0; --i) {
        const QString path = paths.at(i);
        auto *action = menu->addAction(folderIcon, names.at(i));
        connect(action, &QAction::triggered, this, [this, path]() { emit folderActivated(path); });
    }
    button->setMenu(menu);
    return button;
}

void QVFolderBar::collapseOverflowingCrumbs()
{
    const int available = scrollArea->viewport()->width();
    if (available <= 0 || crumbPaths.size() <= 2)
        return;

    rowLayout->activate();
    if (rowWidget->sizeHint().width() <= available)
        return;

    // Remove leading crumbs until the row fits or only the last two levels remain,
    // then stand a single menu button in for everything that was removed
    QStringList hiddenNames;
    QStringList hiddenPaths;
    while (crumbPaths.size() - hiddenPaths.size() > 2
           && rowWidget->sizeHint().width() > available) {
        const int index = hiddenPaths.size();
        hiddenNames << crumbNames.at(index);
        hiddenPaths << crumbPaths.at(index);
        for (int k = 0; k < 2; ++k) {
            QWidget *w = crumbWidgets.at(index * 2 + k);
            rowLayout->removeWidget(w);
            w->hide();
            w->deleteLater();
        }
        rowLayout->activate();
    }

    if (!hiddenPaths.isEmpty()) {
        auto *collapsed = makeCollapsedCrumbButton(hiddenNames, hiddenPaths);
        rowLayout->insertWidget(0, collapsed);
        collapsed->show();
        rowLayout->activate();
    }
}

void QVFolderBar::scrollToCurrentCrumb()
{
    if (!currentCrumb)
        return;
    // Start from the far left so the trail is visible, but make sure the current
    // crumb is on screen if the trail itself is wider than the bar
    scrollArea->horizontalScrollBar()->setValue(0);
    scrollArea->ensureWidgetVisible(currentCrumb, 8, 0);
}

void QVFolderBar::wheelEvent(QWheelEvent *event)
{
    // Scroll the strip horizontally with the wheel
    QScrollBar *bar = scrollArea->horizontalScrollBar();
    int delta = event->angleDelta().y();
    if (delta == 0)
        delta = event->angleDelta().x();
    bar->setValue(bar->value() - delta / 2);
    event->accept();
}

bool QVFolderBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == scrollArea->viewport() && event->type() == QEvent::Wheel) {
        wheelEvent(static_cast<QWheelEvent *>(event));
        return true;
    }
    if (watched == scrollArea->viewport() && event->type() == QEvent::Resize) {
        // The viewport's own resize is the reliable signal for how much room the trail has
        const int width = scrollArea->viewport()->width();
        if (width != lastViewportWidth) {
            lastViewportWidth = width;
            QTimer::singleShot(0, this, &QVFolderBar::rebuild);
        }
    }
    return QWidget::eventFilter(watched, event);
}
