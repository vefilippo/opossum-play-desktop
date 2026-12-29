// Writes the app's icon files from the supplied Opossum Play artwork:
//     make-icons <root of the repo>
// The small build is used at 48 px and below. On the Mac the tile gets the usual margin.
#include <QtCore>
#include <QtGui>
#include <QSvgRenderer>

static QString s_Root;

static QImage draw(int size, double margin = 0)
{
    const QString art = size <= 48 ? "scripts/icons/play-small-icon.svg" : "app/res/opossum-play.svg";
    QSvgRenderer svg(s_Root + "/" + art);
    if (!svg.isValid()) {
        qFatal("cannot read %s", qPrintable(art));
    }
    QImage image(size, size, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const double edge = size * margin;
    svg.render(&painter, QRectF(edge, edge, size - 2 * edge, size - 2 * edge));
    return image;
}

static QByteArray png(const QImage& image)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return data;
}

static void write(const QString& name, const QByteArray& data)
{
    QFile file(s_Root + "/" + name);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        qFatal("cannot write %s", qPrintable(name));
    }
}

static QByteArray ico(const QList<int>& sizes)
{
    QByteArray head, body;
    QDataStream out(&head, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out << quint16(0) << quint16(1) << quint16(sizes.size());
    for (int size : sizes) {
        const QByteArray data = png(draw(size));
        out << quint8(size % 256) << quint8(size % 256) << quint8(0) << quint8(0) << quint16(1) << quint16(32)
            << quint32(data.size()) << quint32(6 + 16 * sizes.size() + body.size());
        body += data;
    }
    return head + body;
}

static QByteArray icns()
{
    const QList<QPair<QByteArray, int>> kinds = {
        {"ic11", 32}, {"ic12", 64}, {"ic07", 128}, {"ic13", 256}, {"ic08", 256}, {"ic14", 512}, {"ic09", 512}, {"ic10", 1024}};
    QByteArray body;
    QDataStream out(&body, QIODevice::WriteOnly);
    for (const auto& kind : kinds) {
        const QByteArray data = png(draw(kind.second, kind.second <= 48 ? 0.03 : 0.0977));
        out.writeRawData(kind.first.constData(), 4);
        out << quint32(data.size() + 8);
        out.writeRawData(data.constData(), data.size());
    }
    QByteArray head;
    QDataStream start(&head, QIODevice::WriteOnly);
    start.writeRawData("icns", 4);
    start << quint32(body.size() + 8);
    return head + body;
}

// The window of the Mac's disk image: cream and plum, with an arrow from the app to Applications
static QImage dmgBackground()
{
    QImage image(660, 400, QImage::Format_RGB32);
    image.fill(QColor("#FBF4E9"));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor("#3B1F3A"), 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolyline(QPolygonF({{320, 152}, {340, 170}, {320, 188}}));
    // The accent of Opossum Play
    painter.fillRect(0, 392, 660, 8, QColor("#F2A33A"));
    return image;
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    if (argc != 2) {
        qFatal("make-icons <root of the repo>");
    }
    s_Root = QString::fromLocal8Bit(argv[1]);
    write("app/opossum-play.ico", ico({16, 20, 24, 32, 40, 48, 64, 128, 256}));
    write("app/opossum-play.icns", icns());
    write("app/opossum-play.png", png(draw(256)));
    write("app/opossum-play_wix.png", png(draw(64)));
    for (int size : {16, 24, 32, 48, 64, 256}) {
        write(QString("app/res/icon/%1.png").arg(size), png(draw(size)));
    }
    write("scripts/dmg-background.png", png(dmgBackground()));
    return 0;
}
