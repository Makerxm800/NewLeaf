#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QUrl>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>

static constexpr auto currentVersion = NEWLEAF_VERSION;
static constexpr auto releaseApi = "https://api.github.com/repos/Makerxm800/NewLeaf/releases?per_page=1";
static constexpr auto releasesPage = "https://github.com/Makerxm800/NewLeaf/releases/latest";

class NewLeafWindow final : public QWidget {
    Q_OBJECT
public:
    NewLeafWindow() : network(this) {
        setWindowTitle("NewLeaf (Beta)");
        resize(860, 560);
        setMinimumSize(680, 420);
        auto *root = new QVBoxLayout(this);
        auto *top = new QHBoxLayout;
        auto *brand = new QLabel("🍃  NewLeaf <span style='color:#65bd78'>(Beta)</span>");
        brand->setTextFormat(Qt::RichText);
        brand->setStyleSheet("font-size:24px;font-weight:700");
        top->addWidget(brand);
        top->addStretch();
        autoCheck = new QPushButton("Check for updates");
        top->addWidget(autoCheck);
        root->addLayout(top);

        status = new QLabel("Ready. NewLeaf uses your system package manager to find updates.");
        status->setStyleSheet("color:#718096;padding:6px 0");
        status->setTextFormat(Qt::RichText);
        status->setTextInteractionFlags(Qt::TextBrowserInteraction);
        status->setOpenExternalLinks(true);
        root->addWidget(status);
        table = new QTableWidget(0, 3);
        table->setHorizontalHeaderLabels({"Application", "Installed", "Available"});
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        root->addWidget(table, 1);

        auto *bottom = new QHBoxLayout;
        auto *scan = new QPushButton("Scan installed apps");
        auto *update = new QPushButton("Update selected");
        auto *all = new QPushButton("Update all");
        bottom->addWidget(scan); bottom->addStretch(); bottom->addWidget(update); bottom->addWidget(all);
        root->addLayout(bottom);
        connect(scan, &QPushButton::clicked, this, &NewLeafWindow::scanApps);
        connect(update, &QPushButton::clicked, this, &NewLeafWindow::updateSelected);
        connect(all, &QPushButton::clicked, this, &NewLeafWindow::updateAll);
        connect(autoCheck, &QPushButton::clicked, this, &NewLeafWindow::checkAppUpdate);
        setStyleSheet("QWidget{background:#f7faf7;color:#203027;font-family:'Segoe UI',Arial} QTableWidget{background:white;border:1px solid #dce7dc;gridline-color:#edf2ed} QPushButton{padding:9px 14px;background:#e6f4e8;border:0;border-radius:6px} QPushButton:hover{background:#d1ebd5}");
        scanApps();
        checkAppUpdate();
    }

private slots:
    void scanApps() {
        table->setRowCount(0);
#ifdef Q_OS_WIN
        run("winget", {"upgrade", "--accept-source-agreements", "--disable-interactivity"}, [this](const QString &out, int code) {
            if (code != 0) { status->setText("Could not query WinGet. Install or update App Installer, then scan again."); return; }
            const auto lines = out.split('\n');
            int separator = -1;
            for (int i=0; i<lines.size(); ++i) if (lines[i].contains("---")) { separator=i; break; }
            if (separator < 1) { status->setText("WinGet returned an unrecognized table. Update App Installer and try again."); return; }
            const auto header = lines[separator-1];
            const int idStart = header.indexOf("Id", header.indexOf("Name"));
            const int versionStart = header.indexOf("Version", idStart);
            const int availableStart = header.indexOf("Available", versionStart);
            if (idStart < 0 || versionStart < 0 || availableStart < 0) { status->setText("WinGet returned an unrecognized table."); return; }
            for (int i=separator+1; i<lines.size(); ++i) {
                const auto line = lines[i];
                if (line.trimmed().isEmpty() || line.contains("upgrades available")) continue;
                const QString name = line.left(idStart).trimmed();
                const QString id = line.mid(idStart, versionStart-idStart).trimmed();
                const QString installed = line.mid(versionStart, availableStart-versionStart).trimmed();
                const QString available = line.mid(availableStart).simplified().section(' ',0,0);
                if (id.isEmpty() || name.isEmpty()) continue;
                const int row = table->rowCount(); table->insertRow(row);
                table->setItem(row, 0, new QTableWidgetItem(name));
                table->setItem(row, 1, new QTableWidgetItem(installed));
                table->setItem(row, 2, new QTableWidgetItem(available));
                table->item(row, 0)->setData(Qt::UserRole, id);
            }
            status->setText(QString("Found %1 available update(s) with WinGet.").arg(table->rowCount()));
        });
#elif defined(Q_OS_MACOS)
        run("brew", {"outdated", "--json=v2"}, [this](const QString &out, int code) {
            if (code != 0) { status->setText("Could not query Homebrew. Install Homebrew, then scan again."); return; }
            const auto result = QJsonDocument::fromJson(out.toUtf8()).object();
            auto packages = result.value("formulae").toArray();
            const auto casks = result.value("casks").toArray();
            for (const auto &entry : casks) packages.append(entry);
            for (const auto &entry : packages) {
                const auto pkg = entry.toObject();
                const int row = table->rowCount(); table->insertRow(row);
                const QString packageName = pkg.value("token").toString(pkg.value("name").toString());
                table->setItem(row, 0, new QTableWidgetItem(packageName));
                const auto installedVersions=pkg.value("installed_versions").toArray();
                table->setItem(row, 1, new QTableWidgetItem(installedVersions.isEmpty() ? "?" : installedVersions.first().toString()));
                table->setItem(row, 2, new QTableWidgetItem(pkg.value("current_version").toString()));
                table->item(row, 0)->setData(Qt::UserRole, packageName);
            }
            status->setText(QString("Found %1 available update(s) with Homebrew.").arg(table->rowCount()));
        });
#else
        status->setText("NewLeaf Beta currently supports Windows and macOS.");
#endif
    }
    void checkAppUpdate() {
        autoCheck->setEnabled(false);
        QNetworkRequest request{QUrl(releaseApi)};
        request.setRawHeader("Accept", "application/vnd.github+json");
        request.setRawHeader("User-Agent", "NewLeaf-Beta");
        auto *reply = network.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply] {
            autoCheck->setEnabled(true);
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404) {
                status->setText("No NewLeaf release has been published yet."); reply->deleteLater(); return;
            }
            if (reply->error() != QNetworkReply::NoError) {
                status->setText("App update check failed: " + reply->errorString()); reply->deleteLater(); return;
            }
            const auto releases = QJsonDocument::fromJson(reply->readAll()).array();
            const auto release = releases.isEmpty() ? QJsonObject{} : releases.first().toObject();
            const auto latest = release.value("tag_name").toString();
            if (latest.isEmpty()) status->setText("No NewLeaf release is published yet.");
            else if (versionNumber(latest) > versionNumber(currentVersion)) {
                status->setText(QString("NewLeaf %1 is available. <a href='%2'>Open Releases to download</a>.").arg(latest, releasesPage));
            } else status->setText(QString("NewLeaf is up to date (Beta %1). App updates are checked on launch.").arg(currentVersion));
            reply->deleteLater();
        });
    }
    void updateSelected() {
        const int row = table->currentRow(); if (row < 0) { status->setText("Select an app first."); return; }
        updateQueue = {table->item(row, 0)->data(Qt::UserRole).toString()};
        installNext();
    }
    void updateAll() {
        QStringList ids;
        for (int row=0; row<table->rowCount(); ++row) ids << table->item(row,0)->data(Qt::UserRole).toString();
        updateQueue = ids;
        if (!updateQueue.isEmpty()) installNext();
        if (ids.isEmpty()) status->setText("No updates are waiting to install.");
    }

private:
    static int versionNumber(QString v) {
        v.remove(QRegularExpression("^[^0-9]*"));
        const auto parts=v.split('.'); int n=0;
        for (int i=0;i<3;++i) n=n*1000+(i<parts.size()?parts[i].section(QRegularExpression("[^0-9]"),0,0).toInt():0);
        return n;
    }
    template<class Done> void run(const QString &program, const QStringList &args, Done done) {
        auto *process = new QProcess(this);
        connect(process, qOverload<int,QProcess::ExitStatus>(&QProcess::finished), this,
            [process, done](int code, QProcess::ExitStatus) { done(QString::fromLocal8Bit(process->readAllStandardOutput()), code); process->deleteLater(); });
        process->start(program, args);
        if (!process->waitForStarted(1500)) { done({}, -1); process->deleteLater(); }
    }
    void installNext() {
        if (updateQueue.isEmpty()) { status->setText("Update run finished. Refreshing the list…"); scanApps(); return; }
        const QString id = updateQueue.takeFirst();
        status->setText("Updating " + id + "…");
#ifdef Q_OS_WIN
        run("winget", {"upgrade", "--id", id, "--exact", "--accept-package-agreements", "--accept-source-agreements", "--disable-interactivity"}, [this,id](const QString &, int code) {
            if (code != 0) status->setText("Update failed for " + id + ". Try running NewLeaf with permission to install apps.");
            installNext();
        });
#elif defined(Q_OS_MACOS)
        run("brew", {"upgrade", id}, [this,id](const QString &, int code) { if (code != 0) status->setText("Update failed for " + id + "."); installNext(); });
#endif
    }
    QNetworkAccessManager network;
    QTableWidget *table{};
    QLabel *status{};
    QPushButton *autoCheck{};
    QStringList updateQueue;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("NewLeaf (Beta)");
    app.setOrganizationName("Makerxm800");
    NewLeafWindow window; window.show();
    return app.exec();
}

#include "main.moc"

