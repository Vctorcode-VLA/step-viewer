// 对 STEP 实体模型里“产品”的查询，两种模式共用。
#pragma once

#include <string>

#include <Standard_Handle.hxx>
#include <StepBasic_ProductDefinition.hxx>
#include <XSControl_Reader.hxx>

// 产品名，UTF-8；取值规则与 STEPCAFControl_Reader::ReadNames 相同。
std::string ProductName(const occ::handle<StepBasic_ProductDefinition>& product);

// 检查刚转换过的产品是否有几何项没有转换出结果（OCCT 会吞掉单个几何项的异常，只留下空结果）。
// 没有问题时返回空字符串，否则返回原因。
std::string MissingGeometryReason(XSControl_Reader& reader,
                                  const occ::handle<StepBasic_ProductDefinition>& product);
