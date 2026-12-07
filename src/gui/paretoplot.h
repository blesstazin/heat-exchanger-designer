// Собственный виджет (QPainter): облако допустимых решений и Парето-фронт
// «площадь поверхности — мощность на прокачку».
#pragma once

#include <QPointF>
#include <QVector>
#include <QWidget>

class ParetoPlot : public QWidget {
    Q_OBJECT
public:
    explicit ParetoPlot(QWidget* parent = nullptr);

    struct Point {
        double area;    // м2
        double power;   // Вт
        int index;      // индекс в SearchResult::all
        bool front;     // на Парето-фронте
    };
    void setData(const QVector<Point>& pts, int bestIndex, int selectedIndex);
    void setSelected(int index);
    void clear();

signals:
    void pointClicked(int index);  // пользователь выбрал точку на графике

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;

private:
    QRectF plotRect() const;
    QPointF toScreen(double area, double power) const;

    QVector<Point> pts_;
    int best_ = -1, selected_ = -1;
    double xMin_ = 0, xMax_ = 1, yMin_ = 0, yMax_ = 1;  // y — в log10
};
