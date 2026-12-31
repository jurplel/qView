#include <QtTest>
#include <QBuffer>
#include <QTemporaryDir>

#include "qvgraphicsview.h"

#include "qvapplication.h"

class ActionManagerTests : public QObject
{
    Q_OBJECT

public:
    ActionManagerTests();
    ~ActionManagerTests();

private slots:
    void testClonedActionsUntracked();
    void pasteClipboardImages();
    void pastePrefersFileUrls();
};

ActionManagerTests::ActionManagerTests() { }

ActionManagerTests::~ActionManagerTests() { }

void ActionManagerTests::testClonedActionsUntracked()
{
    // Get initial counts of certain actions
    int fullscreenCount = qvApp->getActionManager().getAllInstancesOfAction("fullscreen").length();
    int openCount = qvApp->getActionManager().getAllInstancesOfAction("open").length();
    qDebug() << fullscreenCount;

    // Have window clone actions
    MainWindow window;
    window.show();
    // Make sure they were cloned
    QVERIFY(qvApp->getActionManager().getAllInstancesOfAction("fullscreen").length()
            != fullscreenCount);
    QVERIFY(qvApp->getActionManager().getAllInstancesOfAction("open").length() != openCount);
    // Untrack them
    window.close();

    // Make sure the count has not changed from the initial
    QCOMPARE(qvApp->getActionManager().getAllInstancesOfAction("fullscreen").length(),
             fullscreenCount);
    QCOMPARE(qvApp->getActionManager().getAllInstancesOfAction("open").length(), openCount);
}

void ActionManagerTests::pasteClipboardImages()
{
    const auto recents = qvApp->getActionManager().getRecentsList();
    QVGraphicsView view;
    QSignalSpy cancelled(&view, &QVGraphicsView::cancelSlideshow);
    QSignalSpy changed(&view, &QVGraphicsView::fileChanged);
    QMimeData mime;
    QImage image(8, 6, QImage::Format_ARGB32);
    image.fill(Qt::red);
    mime.setImageData(image);
    view.loadMimeData(&mime);
    QTRY_COMPARE(changed.count(), 1);
    QCOMPARE(view.getLoadedPixmap().toImage().pixelColor(0, 0), QColor(Qt::red));
    const QString first = view.getCurrentFileDetails().fileInfo.absoluteFilePath();
    QVERIFY(QFileInfo::exists(first));
    QCOMPARE(cancelled.count(), 1);
    QCOMPARE(view.getCurrentFileDetails().folderFileInfoList.size(), 1);

    image.fill(Qt::blue);
    QBuffer png;
    QVERIFY(png.open(QIODevice::WriteOnly));
    QVERIFY(image.save(&png, "PNG"));
    mime.clear();
    mime.setData("image/png", png.data());
    view.loadMimeData(&mime);
    QTRY_COMPARE(changed.count(), 2);
    QCOMPARE(view.getLoadedPixmap().toImage().pixelColor(0, 0), QColor(Qt::blue));
    const QString second = view.getCurrentFileDetails().fileInfo.absoluteFilePath();
    QVERIFY(first != second);
    QVERIFY(!QFileInfo::exists(first));
    QVERIFY(QFileInfo::exists(second));
    QCOMPARE(cancelled.count(), 2);
    QVERIFY(qvApp->getActionManager().getRecentsList() == recents);
    view.reloadFile();
    QTRY_COMPARE(changed.count(), 3);
    QCOMPARE(view.getLoadedPixmap().toImage().pixelColor(0, 0), QColor(Qt::blue));

    mime.setData("image/png", "not a png");
    view.loadMimeData(&mime);
    QCOMPARE(view.getCurrentFileDetails().fileInfo.absoluteFilePath(), second);
    QCOMPARE(cancelled.count(), 2);
    view.closeImage();
    QVERIFY(!QFileInfo::exists(second));
    QVERIFY(!QFileInfo::exists(QFileInfo(second).absolutePath()));
}

void ActionManagerTests::pastePrefersFileUrls()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("original.png");
    QImage image(8, 6, QImage::Format_ARGB32);
    image.fill(Qt::green);
    QVERIFY(image.save(path));

    QVGraphicsView view;
    QSignalSpy changed(&view, &QVGraphicsView::fileChanged);
    QMimeData mime;
    mime.setUrls({ QUrl::fromLocalFile(path) });
    image.fill(Qt::red);
    mime.setImageData(image);
    view.loadMimeData(&mime);
    QTRY_COMPARE(changed.count(), 1);
    QCOMPARE(view.getCurrentFileDetails().fileInfo, QFileInfo(path));
    QCOMPARE(view.getLoadedPixmap().toImage().pixelColor(0, 0), QColor(Qt::green));
}

int main(int argc, char *argv[])
{
    QVApplication app(argc, argv);
    ActionManagerTests actionManagerTests;
    return QTest::qExec(&actionManagerTests, argc, argv);
}

#include "tst_actionmanagertests.moc"
