#include "NativeGradient.hpp"
#include "MixedFilament.hpp"
#include "Model.hpp"
#include "PrintConfig.hpp"
#include "Print.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <stdexcept>

namespace Slic3r {

namespace {
constexpr std::array<const char*, 3> filament_features{"wall_filament", "sparse_infill_filament", "solid_infill_filament"};

void flatten_material_overrides(ModelVolume& volume)
{
    if (volume.material_id().empty())
        return;
    const auto&        material = volume.material()->config.get();
    DynamicPrintConfig merged(volume.config.get());
    PrintRegionConfig  allowed;
    // A material extruder overrides all earlier feature selectors. A zero
    // feature selector inherits the previous value rather than erasing it.
    if (const auto* extruder = material.option("extruder"); extruder != nullptr && extruder->getInt() != 0) {
        merged.set_key_value("extruder", extruder->clone());
        for (const char* key : filament_features)
            merged.erase(key);
    }
    for (auto it = material.cbegin(); it != material.cend(); ++it) {
        if (allowed.option(it->first, false) == nullptr)
            continue;
        if (std::find(filament_features.begin(), filament_features.end(), it->first) != filament_features.end() && it->second->getInt() <= 0)
            continue;
        merged.set_key_value(it->first, it->second->clone());
    }
    volume.config.assign_config(std::move(merged));
    volume.set_material_id({});
}

void remap_part_paint(ModelVolume& volume, size_t source_filaments, size_t total_filaments, const std::map<int, int>& aliases)
{
    if (volume.mmu_segmentation_facets.empty())
        return;
    EnforcerBlockerStateMap state_map;
    for (size_t i = 0; i < state_map.size(); ++i)
        state_map[i] = i <= source_filaments ? EnforcerBlockerType(i) : EnforcerBlockerType::NONE;
    for (const auto& alias : aliases)
        state_map[size_t(alias.first)] = EnforcerBlockerType(alias.second);
    // Preserve split leaves and implicit NONE roots. Invalid original paint
    // must never acquire an alias allocated for a different printable part.
    volume.remap_extruder_ids(total_filaments, state_map);
}

bool overlaps(const BoundingBoxf3& a, const BoundingBoxf3& b)
{
    return (a.max.array() >= b.min.array()).all() && (b.max.array() >= a.min.array()).all();
}
} // namespace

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

    if (active_parts) {
        // Adding aliases must not make an originally invalid source selector
        // accidentally refer to a newly allocated internal recipe.
        const auto clamp_source = [original_filaments](auto& local) {
            for (const char* key : {"extruder", "wall_filament", "sparse_infill_filament", "solid_infill_filament", "support_filament",
                                    "support_interface_filament"})
                if (local.has(key) && local.opt_int(key) > int(original_filaments))
                    local.set_key_value(key, new ConfigOptionInt(1));
        };
        clamp_source(config);
        for (auto* object : model.objects) {
            clamp_source(object->config);
            for (auto& range : object->layer_config_ranges)
                clamp_source(range.second);
            for (auto* volume : object->volumes) {
                flatten_material_overrides(*volume);
                clamp_source(volume->config);
            }
        }
    }

    PrintRegionConfig default_region;
    default_region.apply(config, true);
    for (auto* object : model.objects) {
        for (auto* volume : object->volumes) {
            if (!volume->is_model_part())
                continue;
            const PrintRegionConfig effective = region_config_from_model_volume(default_region, nullptr, *volume, original_filaments);
            std::vector<PrintRegionConfig> contexts{effective};
            for (const auto& range : object->layer_config_ranges)
                contexts.emplace_back(region_config_from_model_volume(default_region, &range.second.get(), *volume, original_filaments));
            std::map<int, size_t> source_rows;
            const auto            collect = [&](const PrintRegionConfig& region) {
                for (const int filament :
                     {region.wall_filament.value, region.sparse_infill_filament.value, region.solid_infill_filament.value}) {
                    const int index = manager.mixed_index_from_filament_id(filament, colours->values.size());
                    if (index >= 0 && size_t(index) < original_rows && rows[index].enabled && !rows[index].deleted &&
                        rows[index].gradient_enabled && rows[index].gradient_per_part)
                        source_rows.emplace(filament, size_t(index));
                }
            };
            const auto bounds = volume->mesh().transformed_bounding_box(volume->get_matrix());
            for (const auto& context : contexts) {
                collect(context);
                for (const auto* modifier : object->volumes)
                    if (modifier->is_modifier() && overlaps(bounds, modifier->mesh().transformed_bounding_box(modifier->get_matrix())))
                        collect(region_config_from_model_volume(context, nullptr, *modifier, original_filaments));
            }
            const auto& paint_states = volume->mmu_segmentation_facets.get_data().used_states;
            for (size_t filament = 1; filament <= original_filaments && filament < paint_states.size(); ++filament)
                if (paint_states[filament]) {
                    const int index = manager.mixed_index_from_filament_id(int(filament), colours->values.size());
                    if (index >= 0 && size_t(index) < original_rows && rows[index].enabled && !rows[index].deleted &&
                        rows[index].gradient_enabled && rows[index].gradient_per_part)
                        source_rows.emplace(int(filament), size_t(index));
                }
            if (source_rows.empty()) {
                if (active_parts)
                    remap_part_paint(*volume, original_filaments, manager.total_filaments(colours->values.size()), {});
                continue;
            }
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
            for (const char* feature : filament_features) {
                const int  source = effective.option(feature)->getInt();
                const auto mapped = remap.find(source);
                // Freeze all three effective assignments. Changing the default
                // must not overwrite an unrelated physical-feature override.
                volume->config.set_key_value(feature, new ConfigOptionInt(mapped == remap.end() ? source : mapped->second));
            }
            remap_part_paint(*volume, original_filaments, manager.total_filaments(colours->values.size()), remap);
            volume->native_gradient_filaments = std::move(remap);
        }
    }
    for (auto& row : rows)
        row.gradient_per_part = false;
    config.set_key_value("mixed_filament_definitions", new ConfigOptionString(manager.serialize_custom_entries()));
    return true;
}

} // namespace Slic3r
