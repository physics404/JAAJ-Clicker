#pragma once
#include <optional>

namespace items {
    enum class Category : int { Blocks, FishingRod, Projectiles, Buckets };

    inline constexpr int kCategoryCount = 4;

    struct CategoryInfo {
        const char* label;
        const char* description;
    };

    inline constexpr CategoryInfo kCategories[kCategoryCount] = {
        {"Blocks", "All placeable blocks"},
        {"Rod", "Fishing rod"},
        {"Projectiles", "Snowballs and eggs"},
        {"Buckets", "Empty, water and lava buckets"},
    };

    inline constexpr int kLastBlockId    = 255;
    inline constexpr int kFishingRodId   = 346;
    inline constexpr int kSnowballId     = 332;
    inline constexpr int kEggId          = 344;
    inline constexpr int kBucketId       = 325;
    inline constexpr int kWaterBucketId  = 326;
    inline constexpr int kLavaBucketId   = 327;

    inline std::optional<Category> Categorize(int itemId) {
        if (itemId > 0 && itemId <= kLastBlockId) return Category::Blocks;
        switch (itemId) {
        case kFishingRodId:  return Category::FishingRod;
        case kSnowballId:
        case kEggId:         return Category::Projectiles;
        case kBucketId:
        case kWaterBucketId:
        case kLavaBucketId:  return Category::Buckets;
        default:             return std::nullopt;
        }
    }
}
