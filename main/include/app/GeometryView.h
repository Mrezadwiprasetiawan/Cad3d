#pragma once

#include <QList>
#include <QPointer>
#include <QString>

#include <memory>
#include <vector>

#include <ui/TabMenuBar.h>
#include <ui/View.h>

#include <cad/geometry_api.h>

#include <deque>
#include <map>

class QLabel;
class QScrollArea;

namespace app {

class BlockCard;

class GeometryView : public ui::View {
    Q_OBJECT

public:
    explicit GeometryView(QWidget* parent = nullptr);

    const cad::Document& document() const { return document_; }
    // Memuat dokumen baru dan mengosongkan riwayat undo/redo.
    void setDocument(cad::Document document);
    // Mengganti dokumen sebagai satu langkah yang bisa di-undo.
    void replaceDocument(cad::Document document);
    void addBlock(const QString& typeId);
    void addChild(const std::vector<int>& path, const QString& typeId);
    cad::Block* blockAt(const std::vector<int>& path);
    bool duplicateBlock(const std::vector<int>& path, bool withChildren);
    bool applyModifier(const std::vector<int>& path, int modifier);
    bool applyMerge(const std::vector<int>& path, int merge);

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    int undoDepth() const { return static_cast<int>(undo_.size()); }
    int redoDepth() const { return static_cast<int>(redo_.size()); }
    bool undo();
    bool redo();

    void setStatus(const QString& text, bool error);
    void setSelectionInfos(const std::vector<cad::SelectionInfo>& infos);
    void stepElement(const std::vector<int>& path, int modifier, int element, int delta);

    int focusBlock() const { return focusBlock_; }
    int focusModifier() const { return focusModifier_; }
    bool pickTarget(int& block, int& modifier, cad::SelectionKind& kind) const;
    bool togglePickedElement(int element);
    // Menambah (atau, bila `subtract`, melepas) banyak elemen sekaligus ke seleksi modifier yang sedang dipilih; satu langkah undo.
    bool applyPickedElements(const std::vector<int>& elements, bool subtract);

    // Binding block ke animasi (diatur dari mode Animasi). `order` = indeks preorder block. Kaku: satu bone; Skin: semua
    // bone satu armature dengan bobot per vertex. Keduanya saling lepas; 0 melepas. Satu langkah undo, geometri dievaluasi ulang.
    bool setBlockRigid(int order, int bone);
    bool setBlockSkin(int order, int armature);
    bool setSkinSharpness(int order, double sharpness);
    // `changes`: vertex -> bobot baru (kosong = kembali ke otomatis). `vertexCount` = jumlah vertex mesh hasil block.
    bool setSkinOverrides(int order, int vertexCount, const std::map<int, std::vector<cad::Influence>>& changes);
    bool clearSkinOverrides(int order);

    const cad::Animation& animation() const { return document_.animation; }
    // Mengganti data animasi sebagai satu langkah undo (tanpa evaluasi ulang geometri); memancarkan animationChanged().
    void setAnimation(cad::Animation animation, const QString& coalesceKey = {});

    const cad::Stage& stage() const { return document_.stage; }
    // Mengganti kamera/cahaya sebagai satu langkah undo (tanpa evaluasi ulang geometri); memancarkan stageChanged().
    void setStage(cad::Stage stage, const QString& coalesceKey = {});

    void setLibrary(std::vector<cad::LibraryMesh> library);
    void addToLibrary(const QString& name, std::shared_ptr<const cad::Mesh> mesh);
    bool renameLibrary(int index, const QString& name);
    bool removeFromLibrary(int index);
    static QString manageLibraryId() { return QStringLiteral("library:manage"); }
    const std::vector<cad::LibraryMesh>& library() const { return document_.library; }
    static QList<ui::TabMenuBar::Group> menuGroups(const std::vector<cad::LibraryMesh>& library = {});

signals:
    void changed();
    void animationChanged();
    void stageChanged();
    void bindingsChanged();
    void focusChanged(int block, int modifier);
    void pickModeChanged(bool active);
    void bakeRequested(int block);
    void libraryChanged();
    void libraryModified();

protected:
    bool event(QEvent* event) override;

private:
    void rebuildCards();
    void commit(const QString& coalesceKey = {}, bool geometry = true, bool stage = false);
    QString boneSignature() const;
    void trimHistory();
    void restore(cad::Document document);
    void buildLevel(ui::View* container, std::vector<cad::Block>& blocks, std::vector<int>& path, int& number);
    void removeBlock(const std::vector<int>& path);
    void requestDuplicate(const std::vector<int>& path);
    std::vector<std::pair<int, QString>> mergeTargets(int exceptId) const;
    cad::Block blockFromId(const QString& id) const;
    QString uniqueLibraryName(const QString& wanted, int ignore) const;
    bool mergeLibrary(const std::vector<cad::LibraryMesh>& entries);
    void applySelectionInfos();
    static QString describeElement(const cad::ElementInfo& element);
    int infoCount(const std::vector<int>& path, int modifier) const;
    void applyTheme();
    void updateMinimumWidth();
    void setFocusTarget(int block, int modifier);
    void setPickTarget(int block, int modifier);
    cad::Block* blockByPreorder(int target);
    int preorderOfPath(const std::vector<int>& path) const;

    cad::Document document_;
    QLabel* caption_;
    QScrollArea* scroll_;
    ui::View* cards_ = nullptr;
    QLabel* status_;
    bool statusError_ = false;
    std::vector<QPointer<BlockCard>> cardOrder_;
    std::map<std::pair<int, int>, cad::SelectionInfo> selectionInfos_;
    int focusBlock_ = -1;
    int focusModifier_ = -1;
    int pickBlock_ = -1;
    int pickModifier_ = -1;
    bool rebuilding_ = false;
    cad::Document committed_;
    std::deque<cad::Document> undo_;
    std::deque<cad::Document> redo_;
    QString lastKey_;
    qint64 lastCommitMs_ = 0;
    QString boneSignature_;
};

}  // namespace app
