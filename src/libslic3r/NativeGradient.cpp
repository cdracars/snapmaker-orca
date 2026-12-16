#include "NativeGradient.hpp"
#include "MixedFilament.hpp"
#include "Model.hpp"
#include "PrintConfig.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <stdexcept>

namespace Slic3r {

// Shared with PrintApply.cpp. Resolve the same object/part/material precedence
// that the slicer uses instead of interpreting only the default extruder.
PrintRegionConfig region_config_from_model_volume(const PrintRegionConfig&, const DynamicPrintConfig*, const ModelVolume&, size_t);

bool prepare_native_gradient_parts(Model& model, DynamicPrintConfig& config)
{
    const auto* definitions = config.option<ConfigOptionString>("mixed_filament_definitions");
    const auto* colours     = config.option<ConfigOptionStrings>("filament_colour");
    if (definitions == nullptr || colours == nullptr || definitions->value.find(",rp1") == std::string::npos)
        return false;

    MixedFilamentManager manager;
    manager.auto_generate(colours->values);
    manager.load_custom_entries(definitions->value, colours->values);
    auto&        rows               = manager.mixed_filaments();
    const size_t original_rows      = rows.size();
    const size_t original_filaments = manager.total_filaments(colours->values.size());
    uint64_t     next_stable_id     = 0;
    for (const auto& row : rows)
        next_stable_id = std::max(next_stable_id, row.stable_id);

    const bool active_parts = std::any_of(rows.begin(), rows.end(), [](const auto& row) {
        return row.enabled && !row.deleted && row.gradient_enabled && row.gradient_per_part;
    });
    if (active_parts && (!config.opt_bool("dithering_local_z_whole_objects") || !config.opt_bool("dithering_local_z_infill")))
        throw std::invalid_argument("Native per-part gradients require Full domain and infill subdivision");

    PrintRegionConfig default_region;
    default_region.apply(config, true);
    for (auto* object : model.objects) {
        for (auto* volume : object->volumes) {
            if (!volume->is_model_part())
                continue;
            const PrintRegionConfig effective = region_config_from_model_volume(default_region, nullptr, *volume, original_filaments);
            const std::vector<std::pair<const char*, int>> features{{"wall_filament", effective.wall_filament.value},
                                                                    {"sparse_infill_filament", effective.sparse_infill_filament.value},
                                                                    {"solid_infill_filament", effective.solid_infill_filament.value}};
            std::map<int, size_t>                          source_rows;
            for (const auto& feature : features) {
                const int index = manager.mixed_index_from_filament_id(feature.second, colours->values.size());
                if (index >= 0 && size_t(index) < original_rows && rows[index].enabled && !rows[index].deleted &&
                    rows[index].gradient_enabled && rows[index].gradient_per_part)
                    source_rows.emplace(feature.second, size_t(index));
            }
            if (source_rows.empty())
                continue;
            // Match native Orca's object-domain fallback for painted and fuzzy
            // volumes. Paint keeps its original virtual recipe identity.
            if (!volume->mmu_segmentation_facets.empty() || effective.fuzzy_skin.value != FuzzySkinType::None)
                continue;
            for (const auto* other : object->volumes)
                if (other->is_modifier())
                    throw std::invalid_argument("Native per-part gradients with parameter modifiers are not yet supported");
            if (!object->layer_config_ranges.empty())
                throw std::invalid_argument("Native per-part gradients with height modifiers are not yet supported");
            if (!volume->material_id().empty() && !volume->material()->config.empty())
                throw std::invalid_argument("Native per-part gradients with material overrides are not yet supported");
            std::map<int, int> remap;
            for (const auto& source : source_rows) {
                if (manager.total_filaments(colours->values.size()) >= MAXIMUM_FILAMENT_NUMBER)
                    throw std::invalid_argument("Native per-part gradients exceed the internal filament limit");
                MixedFilament part_row     = rows[source.second];
                part_row.gradient_per_part = false;
                if (next_stable_id == std::numeric_limits<uint64_t>::max())
                    throw std::invalid_argument("Native gradient stable ID space is exhausted");
                part_row.stable_id   = ++next_stable_id;
                part_row.custom      = true;
                part_row.origin_auto = false;
                rows.push_back(std::move(part_row));
                remap.emplace(source.first, int(manager.total_filaments(colours->values.size())));
            }
            const auto default_id = remap.find(volume->extruder_id());
            if (default_id != remap.end())
                volume->config.set_key_value("extruder", new ConfigOptionInt(default_id->second));
            for (const auto& feature : features) {
                const auto mapped = remap.find(feature.second);
                // Freeze all three effective assignments. Changing the default
                // must not overwrite an unrelated physical-feature override.
                volume->config.set_key_value(feature.first, new ConfigOptionInt(mapped == remap.end() ? feature.second : mapped->second));
            }
        }
    }
    for (auto& row : rows)
        row.gradient_per_part = false;
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(manager.serialize_custom_entries()));
    return true;
}

} // namespace Slic3r
