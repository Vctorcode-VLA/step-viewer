#include "core/model_loader.h"

#include <new>
#include <stdexcept>
#include <string>

#include <Standard_Failure.hxx>
#include <Standard_OutOfMemory.hxx>

#include "core/part_processing.h"
#include "core/step_reader.h"

LoadedModel LoadStepModel(const std::filesystem::path& stepFile, const LoadOptions& options)
{
    try {
        return ProcessParts(ReadSourceParts(stepFile, options), options);
    } catch (const Standard_OutOfMemory&) { // 也由 Standard_Failure 派生，要先捕获
        throw std::bad_alloc();
    } catch (const Standard_Failure& failure) {
        throw std::runtime_error(std::string("几何内核出错：") + failure.what());
    }
}
