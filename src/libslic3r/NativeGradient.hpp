#pragma once

namespace Slic3r {
class Model;
class DynamicPrintConfig;

// Compile independent native part domains on a print-only copy. Returns true
// when per-part flags were consumed. Never call with the user's editable model.
bool prepare_native_gradient_parts(Model& model, DynamicPrintConfig& config);
} // namespace Slic3r
