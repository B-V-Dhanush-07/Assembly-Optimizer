#ifndef GUI_REFERENCECARDDIALOG_H
#define GUI_REFERENCECARDDIALOG_H

// Shows the RISC-V reference card (references/RISCV_CARD.pdf) inside the application.
// The pages are built into the program as images, so nothing has to be installed or found
// on disk. Zoom with the buttons or Ctrl+mouse wheel; use the page buttons to move around.

#include <QDialog>
#include <QPixmap>
#include <QVector>

class QLabel;
class QScrollArea;

class ReferenceCardDialog : public QDialog {
    Q_OBJECT

public:
    explicit ReferenceCardDialog(QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void showPage(int index);
    void setZoom(double zoom);
    void fitWidth();
    void refresh();

    QVector<QPixmap> pages_;
    int              page_ = 0;
    double           zoom_ = 1.0;
    QScrollArea*     scroll_ = nullptr;
    QLabel*          image_  = nullptr;
    QLabel*          pageLabel_ = nullptr;
    QLabel*          zoomLabel_ = nullptr;
};

#endif
