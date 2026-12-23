#include "core/step_reader.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <istream>
#include <stdexcept>
#include <streambuf>
#include <utility>

#include <STEPCAFControl_Reader.hxx>
#include <TDocStd_Document.hxx>
#include <XCAFDoc_ShapeTool.hxx>

#include "core/assembly_nodes.h"
#include "core/assembly_parts.h"
#include "core/load_cancel.h"

namespace {

void Report(const LoadOptions& options, LoadStage stage, double fraction)
{
    if (options.onProgress) {
        options.onProgress(stage, std::min(fraction, 1.0));
    }
}

// OpenCASCADE 读文件时没有进度和取消接口，所以由数据源来做：每读一块报一次进度，
// 取消后假装文件已经结束，让语法分析提前停下。
class StepFileBuffer : public std::streambuf {
public:
    StepFileBuffer(const std::filesystem::path& file, const LoadOptions& options)
        : options_(options)
    {
        if (file_.open(file, std::ios::in | std::ios::binary) != nullptr) {
            size_ = file_.pubseekoff(0, std::ios::end, std::ios::in);
            file_.pubseekoff(0, std::ios::beg, std::ios::in);
        }
    }

    bool IsOpen() const { return file_.is_open(); }

protected:
    int_type underflow() override
    {
        if (IsCancelled(options_.cancelRequested)) {
            return traits_type::eof();
        }
        const std::streamsize count = file_.sgetn(buffer_.data(), buffer_.size());
        if (count <= 0) {
            return traits_type::eof();
        }
        bytesRead_ += count;
        Report(options_, LoadStage::ReadFile, static_cast<double>(bytesRead_) / size_);
        setg(buffer_.data(), buffer_.data(), buffer_.data() + count);
        return traits_type::to_int_type(buffer_[0]);
    }

private:
    const LoadOptions& options_;
    std::filebuf file_;
    std::streamoff size_ = 0;
    std::streamoff bytesRead_ = 0;
    std::array<char, 65536> buffer_;
};

class TransferIndicator : public CancelIndicator {
public:
    explicit TransferIndicator(const LoadOptions& options)
        : CancelIndicator(options.cancelRequested), options_(options)
    {
    }

protected:
    void Show(const Message_ProgressScope&, bool) override
    {
        // STEPCAFControl_Reader 把后一半进度留给外部引用的文件，普通文件用不到
        Report(options_, LoadStage::Transfer, 2.0 * GetPosition());
    }

private:
    const LoadOptions& options_;
};

// 读取方式与 stepbench 的 whole 模式一致，颜色除外
occ::handle<TDocStd_Document> ReadDocument(const std::filesystem::path& stepFile,
                                           const LoadOptions& options)
{
    const occ::handle<TDocStd_Document> document = new TDocStd_Document("MDTV-XCAF");
    STEPCAFControl_Reader reader;
    reader.SetNameMode(true);
    reader.SetColorMode(true);
    reader.SetLayerMode(false);
    reader.SetPropsMode(false);
    reader.SetMetaMode(false);
    reader.SetProductMetaMode(false);
    reader.SetSHUOMode(false);
    reader.SetGDTMode(false);
    reader.SetMatMode(false);
    reader.SetViewMode(false);

    Report(options, LoadStage::ReadFile, 0.0);
    ThrowIfCancelled(options.cancelRequested);
    bool isRead = false;
    {
        // 读完就关闭文件：转换还要几十秒，这期间不该挡着别的程序改写或删除它
        StepFileBuffer buffer(stepFile, options);
        std::istream stream(&buffer);
        // 名称要给完整路径：OpenCASCADE 按它所在的文件夹找外部引用的文件，并要求 UTF-8
        isRead = buffer.IsOpen()
                 && reader.ReadStream(stepFile.u8string().c_str(), stream) == IFSelect_RetDone;
    }
    // 取消后读到的是残缺的文件，成功还是失败都不能当真
    ThrowIfCancelled(options.cancelRequested);
    if (!isRead) {
        throw std::runtime_error("读取失败，文件不存在、无法访问或不是有效的 STEP 文件");
    }

    Report(options, LoadStage::Transfer, 0.0);
    const occ::handle<TransferIndicator> indicator = new TransferIndicator(options);
    const bool isTransferred = reader.Transfer(document, indicator->Start());
    // 中断后可能返回 false，也可能照常返回 true，所以先看取消标志
    ThrowIfCancelled(options.cancelRequested);
    if (!isTransferred) {
        throw std::runtime_error("文件中没有可转换的产品");
    }
    // 返回时 reader 连同实体模型和转换映射一起释放，只留下文档里的几何
    return document;
}

} // namespace

SourceModel ReadSourceParts(const std::filesystem::path& stepFile, const LoadOptions& options)
{
    const occ::handle<TDocStd_Document> document = ReadDocument(stepFile, options);
    AssemblyContents assembly = CollectAssembly(document);
    if (assembly.parts.empty()) {
        throw std::runtime_error("文件中没有可转换的产品");
    }

    SourceModel model;
    std::vector<std::int32_t> newPartIndex;
    for (AssemblyPart& source : assembly.parts) {
        TopoDS_Shape shape = XCAFDoc_ShapeTool::GetShape(source.label);
        if (!HasFaces(shape)) {
            newPartIndex.push_back(-1);
            continue; // 只含草图或参考几何，没有可显示的内容，不算失败
        }
        MoveOwnLocationToInstances(shape, source.instances);
        newPartIndex.push_back(static_cast<std::int32_t>(model.parts.size()));
        model.parts.push_back({std::move(source.name),
                               shape,
                               std::move(source.instances),
                               std::move(source.faceColors),
                               std::move(source.instanceColors)});
    }
    model.nodes = std::move(assembly.nodes);
    RemapNodeParts(model.nodes, newPartIndex);
    return model;
}
