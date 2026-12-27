#include <QApplication>
#include <QSlider>
#include <QShortcut>
#include <QKeySequence>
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
#include <QPixmap>
#include <QIcon>
#include <QListView>
#include <QPainterPath>
#include <QImageReader>
#include <QFileInfo>
#include <QDir>
#include <optional>
#include <QPointer>
#include <fstream>
#include "presentation.hpp"
#include "service_playlist.hpp"
#include <QSaveFile>

class Projection : public QWidget {
public:
    QString words;
    std::optional<Slide> slide;
    QString assetRoot;
    bool rich(QPainter& p) {
        if (!slide || slide->elements.empty()) return false;
        for (const auto& e:slide->elements) {
            if (e.box.w<=0 || e.box.h<=0) return false;
            if (e.kind==ElementKind::Text && !e.style) return false;
            if (e.kind!=ElementKind::Text && e.kind!=ElementKind::Shape && e.kind!=ElementKind::Image) return false;
        }
        const double scale=std::min(width()/1920.0,height()/1080.0);
        p.save(); p.translate((width()-1920*scale)/2,(height()-1080*scale)/2); p.scale(scale,scale);
        p.setClipRect(QRectF(0,0,1920,1080));
        p.setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing|QPainter::SmoothPixmapTransform);
        auto color=[](const ElementColor& c){return QColor::fromRgbF(c.r,c.g,c.b,c.a);};
        for (const auto& e:slide->elements) {
            QRectF box(e.box.x,e.box.y,e.box.w,e.box.h);
            p.save(); p.setOpacity(e.opacity); p.translate(box.center()); p.rotate(e.rotation); p.translate(-box.center());
            if (e.kind==ElementKind::Shape) {
                p.setBrush(e.fill?QBrush(color(*e.fill)):QBrush(Qt::NoBrush));
                p.setPen(e.stroke && e.strokeWidth>0?QPen(color(*e.stroke),e.strokeWidth):QPen(Qt::NoPen));
                if(e.shape=="ellipse") p.drawEllipse(box);
                else if(e.shape=="line") p.drawLine(box.topLeft(),box.bottomRight());
                else if(e.shape=="triangle") {QPolygonF poly; poly<<QPointF(box.center().x(),box.top())<<box.bottomRight()<<box.bottomLeft();p.drawPolygon(poly);}
                else p.drawRoundedRect(box,e.cornerRadius,e.cornerRadius);
            } else if(e.kind==ElementKind::Image) {
                auto relative=QString::fromStdString(e.imagePath);
                auto file=QFileInfo(QDir(assetRoot).filePath(relative));
                auto canonical=file.canonicalFilePath();
                if(QDir::isRelativePath(relative) && !assetRoot.isEmpty() && canonical.startsWith(assetRoot+QDir::separator()) && file.isFile() && file.size()<=64*1024*1024) {
                    QImageReader reader(canonical); auto size=reader.size();
                    if(size.isValid() && size.width()<=8192 && size.height()<=8192 && qint64(size.width())*size.height()<=16777216) {
                        auto image=reader.read(); if(!image.isNull()){QSizeF fit=image.size();fit.scale(box.size(),Qt::KeepAspectRatio);p.drawImage(QRectF(box.center()-QPointF(fit.width()/2,fit.height()/2),fit),image);}
                    }
                }
            } else {
                const auto& st=*e.style; auto text=QString::fromStdString(e.text); if(st.uppercase)text=text.toUpper();
                QFont font(QString::fromStdString(st.font));font.setWeight(static_cast<QFont::Weight>(std::clamp(st.weight,100,900)));font.setItalic(st.italic);
                int flags=Qt::TextWordWrap|(st.hAlign=="leading"?Qt::AlignLeft:st.hAlign=="trailing"?Qt::AlignRight:Qt::AlignHCenter)|(st.vAlign=="top"?Qt::AlignTop:st.vAlign=="bottom"?Qt::AlignBottom:Qt::AlignVCenter);
                p.setPen(color(st.color));p.setClipRect(box,Qt::IntersectClip);
                for(int size=int(std::clamp(st.size,1.0,4096.0));;size=std::max(1,size-4)){font.setPixelSize(size);p.setFont(font);auto m=p.boundingRect(box,flags,text);if(!st.shrinkToFit||size==1||(m.width()<=box.width()&&m.height()<=box.height()))break;}
                p.drawText(box,flags,text);
            }
            p.restore();
        }
        p.restore();return true;
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(),Qt::black);
        if(rich(p)) return;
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
    slides->setViewMode(QListView::IconMode);
    slides->setResizeMode(QListView::Adjust);
    slides->setMovement(QListView::Static);
    slides->setIconSize(QSize(240,135));
    slides->setGridSize(QSize(260,175));
    slides->setWordWrap(true);
    slides->setUniformItemSizes(true);
    auto* zoom=new QSlider(Qt::Horizontal);
    zoom->setRange(120,360); zoom->setValue(240);
    zoom->setToolTip("Thumbnail width");
    controls->addWidget(new QLabel("Thumbnails")); controls->addWidget(zoom);
    QObject::connect(zoom,&QSlider::valueChanged,&window,[=](int w){
        slides->setIconSize(QSize(w,w*9/16));
        slides->setGridSize(QSize(w+20,w*9/16+40));
    });
    auto* navigation=new QHBoxLayout;
    auto* serviceList=new QListWidget;
    serviceList->setDragDropMode(QAbstractItemView::InternalMove);
    auto* addEntry=new QPushButton("Add presentations");
    auto* removeEntry=new QPushButton("Remove");
    auto* saveService=new QPushButton("Save service");
    auto* loadService=new QPushButton("Open service");
    auto* sections=new QListWidget;
    sections->setMaximumWidth(220);
    sections->setToolTip("Jump to a presentation section");
    auto* sectionColumn=new QVBoxLayout;
    sectionColumn->addWidget(new QLabel("Service playlist"));
    sectionColumn->addWidget(serviceList);
    for(auto* b:{addEntry,removeEntry,saveService,loadService})sectionColumn->addWidget(b);
    sectionColumn->addWidget(new QLabel("Service sections"));
    sectionColumn->addWidget(sections);
    navigation->addLayout(sectionColumn);
    navigation->addWidget(slides,1);
    layout->addLayout(navigation,1);
    QObject::connect(sections,&QListWidget::itemClicked,&window,[=](QListWidgetItem* item){
        int index=item->data(Qt::UserRole).toInt();
        if(index>=0 && index<slides->count()){
            slides->setCurrentRow(index);
            slides->scrollToItem(slides->item(index));
        }
    });
    auto* monitors=new QHBoxLayout;
    layout->addLayout(monitors);
    auto* preview=new Projection;
    auto* liveMonitor=new Projection;
    for(auto* panel:{preview,liveMonitor}) panel->setMinimumSize(240,135);
    auto* previewColumn=new QVBoxLayout;
    auto* liveColumn=new QVBoxLayout;
    previewColumn->addWidget(new QLabel("Preview")); previewColumn->addWidget(preview);
    liveColumn->addWidget(new QLabel("Live")); liveColumn->addWidget(liveMonitor);
    monitors->addLayout(previewColumn); monitors->addLayout(liveColumn);
    auto* goLive=new QPushButton("Go Live"); controls->addWidget(goLive);
    int liveIndex=-1;
    service::LiveSnapshot snapshot;
    QString previewRoot;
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
        auto assign=[&](Projection& panel,int i,bool blank){
            panel.assetRoot=previewRoot;
            panel.slide.reset(); panel.words.clear();
            if(!blank && i>=0 && size_t(i)<presentation.slides.size()){
                panel.slide=presentation.slides[i];
                panel.words=QString::fromStdString(panel.slide->text);
            }
            panel.update();
        };
        assign(*preview,slides->currentRow(),false);
        for(auto* panel:{&projection,liveMonitor}){
            panel->assetRoot=QString::fromStdString(snapshot.assetRoot.u8string());
            panel->slide=blackout->isChecked()?std::optional<Slide>{}:snapshot.slide;
            panel->words=panel->slide?QString::fromStdString(panel->slide->text):QString{};
            panel->update();
        }
        for(int j=0;j<slides->count();++j){
            auto* item=slides->item(j);
            item->setBackground(j==liveIndex?QBrush(QColor(20,100,65)):QBrush());
            item->setText(j==liveIndex?QStringLiteral("LIVE — ")+QString::fromStdString(presentation.slides[j].label):QString::fromStdString(presentation.slides[j].label));
        }
        goLive->setEnabled(slides->currentRow()>=0 && slides->currentRow()!=liveIndex);
    };
    QObject::connect(goLive,&QPushButton::clicked,&window,[&](){
        const int selected=slides->currentRow();
        if(selected>=0 && size_t(selected)<presentation.slides.size()){liveIndex=selected;snapshot.take(presentation,selected,std::filesystem::u8path(previewRoot.toStdString()));refresh();}
    });
    auto openPath=[&](const QString& path){
        if(path.isEmpty()) return;
        try{
            std::ifstream stream(path.toStdString());
            auto loaded=readPresentation(stream);
            liveIndex=-1;
            presentation=std::move(loaded);
            previewRoot=QFileInfo(path).absoluteDir().canonicalPath();
            slides->clear();
            sections->clear();
            QString lastSection;
            int slideIndex=0;
            Projection thumbnail;
            thumbnail.resize(240,135);
            thumbnail.assetRoot=previewRoot;
            for(const auto& slide:presentation.slides) {
                auto section=QString::fromStdString(slide.section);
                if(section.isEmpty())section=QStringLiteral("Untitled section");
                if(slideIndex==0 || section!=lastSection){
                    auto* entry=new QListWidgetItem(section);
                    entry->setData(Qt::UserRole,slideIndex);
                    sections->addItem(entry);
                    lastSection=section;
                }
                ++slideIndex;
                thumbnail.slide=slide;
                thumbnail.words=QString::fromStdString(slide.text);
                QPixmap frame(thumbnail.size());
                frame.fill(Qt::black);
                thumbnail.render(&frame);
                auto* item=new QListWidgetItem(QIcon(frame),QString::fromStdString(slide.label));
                item->setToolTip(QString::fromStdString(slide.text));
                slides->addItem(item);
            }
            slides->setCurrentRow(presentation.slides.empty()?-1:0);
            refresh();
        }catch(const std::exception& e){QMessageBox::warning(&window,"Cannot open presentation",QString::fromUtf8(e.what()));}
    };
    QObject::connect(open,&QPushButton::clicked,&window,[&](){openPath(QFileDialog::getOpenFileName(&window,"Open presentation",{},"JSON (*.json)"));});
    auto appendEntry=[&](const QString& title,const QString& path){
        auto* item=new QListWidgetItem(title);item->setData(Qt::UserRole,path);serviceList->addItem(item);
    };
    QObject::connect(addEntry,&QPushButton::clicked,&window,[&](){
        for(const auto& path:QFileDialog::getOpenFileNames(&window,"Add presentations",{},"JSON (*.json)"))appendEntry(QFileInfo(path).completeBaseName(),path);
    });
    QObject::connect(removeEntry,&QPushButton::clicked,&window,[&](){if(serviceList->currentRow()>=0)delete serviceList->takeItem(serviceList->currentRow());});
    QObject::connect(serviceList,&QListWidget::itemClicked,&window,[&](QListWidgetItem* item){openPath(item->data(Qt::UserRole).toString());});
    QObject::connect(saveService,&QPushButton::clicked,&window,[&](){
        auto path=QFileDialog::getSaveFileName(&window,"Save service",{},"Service (*.service.json)");
        if(path.isEmpty())return;
        try{
            service::Playlist list;list.name=QFileInfo(path).completeBaseName().toStdString();
            for(int i=0;i<serviceList->count();++i){auto* item=serviceList->item(i);list.add({item->text().toStdString(),std::filesystem::u8path(QDir(QFileInfo(path).absolutePath()).relativeFilePath(item->data(Qt::UserRole).toString()).toStdString())});}
            QSaveFile file(path);auto bytes=QByteArray::fromStdString(service::encode(list).dump(2));
            if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())throw std::runtime_error("Cannot save service");
        }catch(const std::exception& e){QMessageBox::warning(&window,"Save service",QString::fromUtf8(e.what()));}
    });
    QObject::connect(loadService,&QPushButton::clicked,&window,[&](){
        auto path=QFileDialog::getOpenFileName(&window,"Open service",{},"Service (*.service.json)");
        if(path.isEmpty())return;
        try{
            std::ifstream file(std::filesystem::u8path(path.toStdString()));
            auto list=service::decode(nlohmann::json::parse(file));
            serviceList->clear();
            for(const auto& e:list.entries)appendEntry(QString::fromStdString(e.title),QDir(QFileInfo(path).absolutePath()).absoluteFilePath(QString::fromStdString(e.file.u8string())));
        }catch(const std::exception& e){QMessageBox::warning(&window,"Open service",QString::fromUtf8(e.what()));}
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
    auto shortcut=[&](const QKeySequence& key,auto action){
        auto* binding=new QShortcut(key,&window);
        binding->setContext(Qt::WindowShortcut);
        binding->setAutoRepeat(false);
        QObject::connect(binding,&QShortcut::activated,&window,action);
    };
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Return),[&](){if(goLive->isEnabled())goLive->click();});
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_B),[&](){blackout->click();});
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Right),[&](){if(liveIndex+1<int(presentation.slides.size())){slides->setCurrentRow(liveIndex+1);goLive->click();}});
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Left),[&](){if(liveIndex>0){slides->setCurrentRow(liveIndex-1);goLive->click();}});
    goLive->setToolTip("Go Live (Ctrl+Enter)");
    blackout->setToolTip("Blackout / restore (Ctrl+B)");
    refresh();
    window.resize(900,600);
    window.show();
    if(app.arguments().contains("--smoke-test")) return 0;
    return app.exec();
}
