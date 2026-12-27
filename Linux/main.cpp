#include <QApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QListWidget>
#include <QComboBox>
#include <QScreen>
#include <QWindow>
#include <QLabel>
#include <QFileDialog>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <fstream>
#include "presentation.hpp"

class Projection : public QWidget {
public:
    QString words;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),Qt::black);
        p.setPen(Qt::white);
        auto area=rect().adjusted(width()/16,height()/16,-width()/16,-height()/16);
        QFont font("Sans Serif");
        for(int size=qMax(12,height()/13);;size=qMax(12,size-4)){
            font.setPixelSize(size); p.setFont(font);
            auto measured=p.boundingRect(area,Qt::AlignCenter|Qt::TextWordWrap,words);
            if(size==12 || (measured.height()<=area.height() && measured.width()<=area.width())) break;
        }
        p.drawText(area,Qt::AlignCenter|Qt::TextWordWrap,words);
    }
};
int main(int argc,char** argv){
    QApplication app(argc,argv);
    QWidget window;
    window.setWindowTitle("Churchfront Screens");
    auto* layout=new QVBoxLayout(&window);
    auto* controls=new QHBoxLayout;
    layout->addLayout(controls);
    auto* open=new QPushButton("Open presentation");
    auto* displays=new QComboBox;
    auto* output=new QPushButton("Open output");
    auto* blackout=new QPushButton("Blackout");
    blackout->setCheckable(true);
    controls->addWidget(open); controls->addWidget(displays);
    controls->addWidget(output); controls->addWidget(blackout);
    auto* slides=new QListWidget;
    layout->addWidget(slides);
    Projection projection;
    projection.setWindowTitle("Audience output");
    Presentation presentation;
    QList<QPointer<QScreen>> screens;
    auto refreshScreens=[&](){
        displays->clear(); screens.clear();
        for(auto* screen:app.screens()){screens.append(QPointer<QScreen>(screen)); displays->addItem(screen->name());}
    };
    refreshScreens();
    QObject::connect(&app,&QGuiApplication::screenAdded,&window,[&](QScreen*){refreshScreens();});
    QObject::connect(&app,&QGuiApplication::screenRemoved,&window,[&](QScreen*){refreshScreens();});
    auto refresh=[&](){
        int i=slides->currentRow();
        projection.words=(!blackout->isChecked() && i>=0 && size_t(i)<presentation.slides.size())
            ?QString::fromStdString(presentation.slides[i].text):QString();
        projection.update();
    };
    QObject::connect(open,&QPushButton::clicked,&window,[&](){
        auto path=QFileDialog::getOpenFileName(&window,"Open presentation",{},"JSON (*.json)");
        if(path.isEmpty()) return;
        try{
            std::ifstream stream(path.toStdString());
            auto loaded=readPresentation(stream);
            presentation=std::move(loaded);
            slides->clear();
            for(const auto& slide:presentation.slides) slides->addItem(QString::fromStdString(slide.label+" — "+slide.text));
            slides->setCurrentRow(presentation.slides.empty()?-1:0);
            refresh();
        }catch(const std::exception& e){QMessageBox::warning(&window,"Cannot open presentation",QString::fromUtf8(e.what()));}
    });
    QObject::connect(slides,&QListWidget::currentRowChanged,&window,[&](int){refresh();});
    QObject::connect(blackout,&QPushButton::toggled,&window,[&](bool){refresh();});
    QObject::connect(output,&QPushButton::clicked,&window,[&](){
        if(projection.isVisible()){projection.hide();return;}
        int i=displays->currentIndex();
        if(i<0 || i>=screens.size() || !screens[i]) return;
        projection.winId();
        projection.windowHandle()->setScreen(screens[i].data());
        projection.setGeometry(screens[i]->geometry());
        projection.showFullScreen();
    });
    window.resize(900,600);
    window.show();
    if(app.arguments().contains("--smoke-test")) return 0;
    return app.exec();
}
