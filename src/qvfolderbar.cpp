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

// Dark, flat look shared with the overlay Up pill in the main window
static const char *const kFolderBarStyle =
        "#folderBar { background: black; }"
        "#folderBar QScrollArea, #folderBar QScrollArea > QWidget > QWidget { background: transparent; }"
        "#folderBar QToolButton { color: rgba(255, 255, 255, 200); background: transparent;"
        " border: none; border-radius: 4px; padding: 3px 6px; }"
        "#folderBar QToolButton:hover { background: rgba(255, 255, 255, 40); color: white; }"
        "#folderBar QToolButton:pressed { background: rgba(255, 255, 255, 90); }"
        "#folderBar QToolButton:disabled { color: rgba(255, 255, 255, 70); }"
        "#folderBar QToolButton::menu-indicator { image: none; }"
        "#folderBar QToolButton[crumbArrow=\"true\"] { color: rgba(255, 255, 255, 110); padding: 3px 1px; }"
        "#folderBar QToolButton[currentCrumb=\"true\"] { color: white; font-weight: bold; }"
        "#folderBar QLabel { color: rgba(255, 255, 255, 110); background: transparent; }"
        "#folderBar QFrame[barSeparator=\"true\"] { background: rgba(255, 255, 255, 50);"
        " border: none; max-width: 1px; min-width: 1px; margin: 5px 4px; }"
        "#folderBar QMenu { background: #202020; color: white; border: 1px solid rgba(255, 255, 255, 60); }"
        "#folderBar QMenu::item:selected { background: rgba(255, 255, 255, 50); }"
        "#folderBar QMenu::item:disabled { color: rgba(255, 255, 255, 90); }";

static QFrame *makeSeparator(QWidget *parent)
{
    auto *separator = new QFrame(parent);
    separator->setProperty("barSeparator", true);
    separator->setFrameShape(QFrame::NoFrame);
    return separator;
}

QVFolderBar::QVFolderBar(QWidget *parent)
    : QWidget(parent), subfoldersPresent(false), showChips(true), upButton(nullptr),
      scrollArea(nullptr), rowWidget(nullptr), rowLayout(nullptr), currentCrumb(nullptr),
      lastViewportWidth(0)
{
    setObjectName("folderBar");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAutoFillBackground(true);
    // Plain QWidget subclasses only honour stylesheet backgrounds with this attribute
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(kFolderBarStyle);

    auto *outerLayout = new QHBoxLayout(this);
    outerLayout->setContentsMargins(4, 2, 4, 2);
    outerLayout->setSpacing(0);

    upButton = new QToolButton(this);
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
    outerLayout->addWidget(makeSeparator(this));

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
    return QSize(QWidget::sizeHint().width(), rowHeight + margins.top() + margins.bottom() + 4);
}

QSize QVFolderBar::minimumSizeHint() const
{
    return QSize(upButton->minimumSizeHint().width() * 3, sizeHint().height());
}

void QVFolderBar::setShowSubfolderChips(bool show)
{
    if (showChips == show)
        return;
    showChips = show;
    rebuild();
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

QString QVFolderBar::folderDisplayName(const QString &dirPath)
{
    if (dirPath.isEmpty())
        return tr("Computer");
    QString name = QFileInfo(dirPath).fileName();
    if (!name.isEmpty())
        return name;
    // Roots have no file name; show the native form, e.g. "C:\", with the volume label
    name = QDir::toNativeSeparators(dirPath);
#ifdef Q_OS_WIN
    QStorageInfo storage(dirPath);
    if (!storage.name().isEmpty())
        name = QStringLiteral("%1 (%2)").arg(storage.name(), name);
#endif
    return name;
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
    chipWidgets.clear();
    crumbNames.clear();
    crumbPaths.clear();
    while (QLayoutItem *item = rowLayout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
}

QToolButton *QVFolderBar::makeCrumbButton(const QString &text, const QString &path,
                                          bool isCurrent)
{
    auto *button = new QToolButton(rowWidget);
    button->setText(text);
    button->setToolTip(path.isEmpty() ? tr("Computer") : QDir::toNativeSeparators(path));
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    button->setProperty("currentCrumb", isCurrent);
    connect(button, &QToolButton::clicked, this, [this, path]() {
        if (path != currentPath)
            emit folderActivated(path);
    });
    return button;
}

QToolButton *QVFolderBar::makeSubfolderMenuButton(const QString &path)
{
    auto *button = new QToolButton(rowWidget);
    button->setText(QStringLiteral("\u203A")); // ›
    button->setProperty("crumbArrow", true);
    button->setPopupMode(QToolButton::InstantPopup);
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolTip(tr("Show subfolders"));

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
        auto *action = menu->addAction(folderIcon, folderDisplayName(subfolder));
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
    button->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
    button->setText(text);
    button->setToolTip(QDir::toNativeSeparators(path));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setFocusPolicy(Qt::NoFocus);
    connect(button, &QToolButton::clicked, this, [this, path]() { emit folderActivated(path); });
    return button;
}

QToolButton *QVFolderBar::makeCollapsedCrumbButton(const QStringList &names,
                                                   const QStringList &paths)
{
    auto *button = new QToolButton(rowWidget);
    button->setText(QStringLiteral("\u00AB")); // «
    button->setPopupMode(QToolButton::InstantPopup);
    button->setFocusPolicy(Qt::NoFocus);
    button->setToolTip(tr("Show parent folders"));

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

            const QString path = QDir(accumulated).isRoot() ? QDir(accumulated).absolutePath()
                                                            : accumulated;
            segmentPaths << path;
            segmentNames << folderDisplayName(path);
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

    // Subfolders of the current folder
    const QStringList subfolders = listSubfolders(currentPath);
    subfoldersPresent = !subfolders.isEmpty();

    if (showChips) {
        auto *separator = makeSeparator(rowWidget);
        rowLayout->addWidget(separator);
        chipWidgets << separator;

        if (subfolders.isEmpty()) {
            auto *label = new QLabel(tr("No subfolders"), rowWidget);
            label->setContentsMargins(6, 0, 6, 0);
            rowLayout->addWidget(label);
            chipWidgets << label;
        } else {
            for (const auto &subfolder : subfolders) {
                auto *chip = makeChipButton(folderDisplayName(subfolder), subfolder);
                rowLayout->addWidget(chip);
                chipWidgets << chip;
            }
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

    // Never let the scroll area squeeze the row narrower than its contents; it scrolls instead
    rowLayout->activate();
    rowWidget->setMinimumWidth(rowLayout->sizeHint().width());

    updateGeometry();
    // Scroll once the new widgets have been laid out
    QTimer::singleShot(0, this, &QVFolderBar::scrollToCurrentCrumb);
}

int QVFolderBar::widthOf(const QList<QWidget *> &widgets) const
{
    int total = 0;
    for (const auto *w : widgets)
        total += w->sizeHint().width() + rowLayout->spacing();
    return total;
}

void QVFolderBar::collapseOverflowingCrumbs()
{
    const int available = scrollArea->viewport()->width();
    if (available <= 0 || crumbPaths.size() <= 2)
        return;

    rowLayout->activate();

    // Leave the trail as much room as it needs, but keep at least a third of the bar for
    // the chips when there are any (they may still overflow and scroll; that's fine)
    const int chipsWidth = widthOf(chipWidgets);
    const int reservedForChips = qMin(chipsWidth, available / 3);
    const int trailBudget = available - reservedForChips;

    if (widthOf(crumbWidgets) <= trailBudget)
        return;

    // Remove leading crumbs until the trail fits or only the last two levels remain,
    // then stand a single « menu button in for everything that was removed
    QStringList hiddenNames;
    QStringList hiddenPaths;
    QList<QWidget *> remaining = crumbWidgets;
    const int collapsedWidth = 28;
    while (crumbPaths.size() - hiddenPaths.size() > 2
           && widthOf(remaining) + collapsedWidth > trailBudget) {
        const int index = hiddenPaths.size();
        hiddenNames << crumbNames.at(index);
        hiddenPaths << crumbPaths.at(index);
        for (int k = 0; k < 2; ++k) {
            QWidget *w = crumbWidgets.at(index * 2 + k);
            remaining.removeOne(w);
            rowLayout->removeWidget(w);
            w->hide();
            w->deleteLater();
        }
    }

    if (!hiddenPaths.isEmpty()) {
        auto *collapsed = makeCollapsedCrumbButton(hiddenNames, hiddenPaths);
        rowLayout->insertWidget(0, collapsed);
        collapsed->show();
        remaining.prepend(collapsed);
    }
    crumbWidgets = remaining;
    rowLayout->activate();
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
