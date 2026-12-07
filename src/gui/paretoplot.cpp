#include "paretoplot.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

ParetoPlot::ParetoPlot(QWidget* parent) : QWidget(parent) {
    setMinimumSize(400, 300);
    setBackgroundRole(QPalette::Base);
    setAutoFillBackground(true);
}

void ParetoPlot::clear() {
    pts_.clear();
    best_ = selected_ = -1;
    update();
}

void ParetoPlot::setData(const QVector<Point>& pts, int bestIndex, int selectedIndex) {
    pts_ = pts;
    best_ = bestIndex;
    selected_ = selectedIndex;
    if (!pts_.isEmpty()) {
        xMin_ = xMax_ = pts_[0].area;
        yMin_ = yMax_ = std::log10(std::max(pts_[0].power, 1e-6));
        for (const Point& p : pts_) {
            xMin_ = std::min(xMin_, p.area);
            xMax_ = std::max(xMax_, p.area);
            const double ly = std::log10(std::max(p.power, 1e-6));
            yMin_ = std::min(yMin_, ly);
            yMax_ = std::max(yMax_, ly);
        }
        const double dx = std::max(xMax_ - xMin_, 1e-6), dy = std::max(yMax_ - yMin_, 1e-6);
        xMin_ -= 0.03 * dx;
        xMax_ += 0.03 * dx;
        yMin_ = std::floor(yMin_ - 0.03 * dy);
        yMax_ = std::ceil(yMax_ + 0.03 * dy);
    }
    update();
}

void ParetoPlot::setSelected(int index) {
    selected_ = index;
    update();
}

QRectF ParetoPlot::plotRect() const { return QRectF(70, 20, width() - 90, height() - 70); }

QPointF ParetoPlot::toScreen(double area, double power) const {
    const QRectF r = plotRect();
    const double x = r.left() + (area - xMin_) / (xMax_ - xMin_) * r.width();
    const double ly = std::log10(std::max(power, 1e-6));
    const double y = r.bottom() - (ly - yMin_) / (yMax_ - yMin_) * r.height();
    return QPointF(x, y);
}

void ParetoPlot::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = plotRect();
    const QColor axis = palette().color(QPalette::Text);

    if (pts_.isEmpty()) {
        p.setPen(axis);
        p.drawText(rect(), Qt::AlignCenter, "Выполните подбор, чтобы построить Парето-фронт");
        return;
    }

    // Сетка и подписи осей
    p.setPen(QPen(QColor(200, 200, 200), 1, Qt::DotLine));
    QFont f = font();
    if (f.pointSizeF() > 0) f.setPointSizeF(f.pointSizeF() * 0.9);
    p.setFont(f);
    for (int i = 0; i <= 5; ++i) {
        const double a = xMin_ + (xMax_ - xMin_) * i / 5.0;
        const double x = r.left() + r.width() * i / 5.0;
        p.setPen(QPen(QColor(210, 210, 210), 1, Qt::DotLine));
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        p.setPen(axis);
        p.drawText(QRectF(x - 40, r.bottom() + 4, 80, 18), Qt::AlignHCenter, QString::number(a, 'f', 1));
    }
    for (int e = static_cast<int>(yMin_); e <= static_cast<int>(yMax_); ++e) {
        const double y = r.bottom() - (e - yMin_) / (yMax_ - yMin_) * r.height();
        p.setPen(QPen(QColor(210, 210, 210), 1, Qt::DotLine));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(axis);
        p.drawText(QRectF(0, y - 9, r.left() - 6, 18), Qt::AlignRight | Qt::AlignVCenter,
                   QString("1e%1").arg(e));
    }
    p.setPen(axis);
    p.drawRect(r);
    p.drawText(QRectF(r.left(), height() - 24, r.width(), 20), Qt::AlignHCenter,
               "Площадь теплообмена, м²");
    p.save();
    p.translate(14, r.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-120, -10, 240, 20), Qt::AlignHCenter, "Мощность на прокачку, Вт (лог.)");
    p.restore();

    // Все допустимые решения
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(150, 160, 175, 90));
    for (const Point& pt : pts_)
        if (!pt.front) p.drawEllipse(toScreen(pt.area, pt.power), 2.2, 2.2);

    // Фронт: линия + точки
    QVector<Point> front;
    for (const Point& pt : pts_)
        if (pt.front) front.push_back(pt);
    std::sort(front.begin(), front.end(), [](const Point& a, const Point& b) { return a.area < b.area; });
    QPainterPath path;
    for (int i = 0; i < front.size(); ++i) {
        const QPointF s = toScreen(front[i].area, front[i].power);
        if (i == 0) path.moveTo(s);
        else path.lineTo(s);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(32, 96, 200), 2));
    p.drawPath(path);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(32, 96, 200));
    for (const Point& pt : front) p.drawEllipse(toScreen(pt.area, pt.power), 3.5, 3.5);

    // Лучший по критерию и выбранный пользователем
    for (const Point& pt : pts_) {
        if (pt.index == best_) {
            p.setPen(QPen(QColor(220, 60, 40), 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(toScreen(pt.area, pt.power), 7, 7);
        }
        if (pt.index == selected_) {
            p.setPen(QPen(QColor(20, 150, 70), 2));
            p.setBrush(Qt::NoBrush);
            const QPointF s = toScreen(pt.area, pt.power);
            p.drawRect(QRectF(s.x() - 6, s.y() - 6, 12, 12));
        }
    }

    // Легенда
    p.setPen(axis);
    const QPointF lg(r.right() - 230, r.top() + 8);
    p.setBrush(QColor(150, 160, 175, 160));
    p.setPen(Qt::NoPen);
    p.drawEllipse(lg + QPointF(6, 8), 3, 3);
    p.setBrush(QColor(32, 96, 200));
    p.drawEllipse(lg + QPointF(6, 26), 3.5, 3.5);
    p.setPen(QPen(QColor(220, 60, 40), 2));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(lg + QPointF(6, 44), 6, 6);
    p.setPen(axis);
    p.drawText(lg + QPointF(18, 12), "допустимые варианты");
    p.drawText(lg + QPointF(18, 30), "Парето-фронт");
    p.drawText(lg + QPointF(18, 48), "лучший по критерию");
}

void ParetoPlot::mousePressEvent(QMouseEvent* e) {
    if (pts_.isEmpty()) return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPointF pos = e->position();
#else
    const QPointF pos = e->localPos();
#endif
    int bestI = -1;
    double bestD = 1e18;
    for (const Point& pt : pts_) {
        const QPointF s = toScreen(pt.area, pt.power);
        const double d = (s.x() - pos.x()) * (s.x() - pos.x()) + (s.y() - pos.y()) * (s.y() - pos.y());
        if (d < bestD) {
            bestD = d;
            bestI = pt.index;
        }
    }
    if (bestI >= 0 && bestD < 15 * 15) emit pointClicked(bestI);
}
