import Foundation

struct FeatureDefinition: Decodable, Equatable {
    let id: String
    let nameZh: String
    let descriptionZh: String
    let category: String
    let requires: [String]
    let requiresKmod: Bool
    let bssEstKb: Int

    enum CodingKeys: String, CodingKey {
        case id
        case nameZh = "name_zh"
        case descriptionZh = "description_zh"
        case category
        case requires
        case requiresKmod = "requires_kmod"
        case bssEstKb = "bss_est_kb"
    }

    init(from decoder: Decoder) throws {
        let container = try decoder.container(keyedBy: CodingKeys.self)
        id = try container.decode(String.self, forKey: .id)
        nameZh = try container.decode(String.self, forKey: .nameZh)
        descriptionZh = try container.decodeIfPresent(String.self, forKey: .descriptionZh) ?? ""
        category = try container.decodeIfPresent(String.self, forKey: .category) ?? "base"
        requires = try container.decodeIfPresent([String].self, forKey: .requires) ?? []
        requiresKmod = try container.decodeIfPresent(Bool.self, forKey: .requiresKmod) ?? false
        bssEstKb = try container.decodeIfPresent(Int.self, forKey: .bssEstKb) ?? 0
    }
}

enum CatalogError: LocalizedError {
    case invalidManifest(String)
    case unsupportedSchema(Int)
    case unknownDependency(feature: String, dependency: String)
    case invalidProfile(String)

    var errorDescription: String? {
        switch self {
        case .invalidManifest(let detail):
            return "功能清单不是有效的 JSON 或字段不完整：\(detail)"
        case .unsupportedSchema(let version):
            return "功能清单 schema_version=\(version) 不受支持（需要 1）。"
        case .unknownDependency(let feature, let dependency):
            return "功能清单里「\(feature)」依赖了不存在的「\(dependency)」。"
        case .invalidProfile(let name):
            return "预设「\(name)」引用了清单里不存在的功能。"
        }
    }
}

struct FeatureCatalog {
    struct Profile: Equatable, Identifiable {
        let id: String
        let title: String
        let featureIDs: [String]
    }

    struct CategoryGroup: Identifiable {
        let key: String
        let title: String
        let features: [FeatureDefinition]
        var id: String { key }
    }

    static let categoryOrder = ["base", "tab1", "tab2", "tab3", "tab4"]
    static let categoryTitles = [
        "base": "基础模块",
        "tab1": "屏幕与交互",
        "tab2": "拍摄增强",
        "tab3": "色彩与显示",
        "tab4": "系统与扩展",
    ]
    static let profileOrder = ["full", "photo", "video", "lite"]
    static let profileTitles = [
        "full": "完整",
        "photo": "摄影",
        "video": "视频",
        "lite": "精简",
    ]

    let features: [FeatureDefinition]
    let profiles: [Profile]
    let groups: [CategoryGroup]

    private let featureIndex: [String: FeatureDefinition]
    private let profileMap: [String: [String]]

    static let empty = FeatureCatalog(features: [], profiles: [], groups: [], featureIndex: [:], profileMap: [:])

    private struct RawManifest: Decodable {
        let schema_version: Int
        let profiles: [String: [String]]
        let features: [FeatureDefinition]
    }

    init(manifestData: Data) throws {
        let raw: RawManifest
        do {
            raw = try JSONDecoder().decode(RawManifest.self, from: manifestData)
        } catch {
            throw CatalogError.invalidManifest(error.localizedDescription)
        }
        guard raw.schema_version == 1 else {
            throw CatalogError.unsupportedSchema(raw.schema_version)
        }

        let index = Dictionary(uniqueKeysWithValues: raw.features.map { ($0.id, $0) })
        for feature in raw.features {
            for dependency in feature.requires where index[dependency] == nil {
                throw CatalogError.unknownDependency(feature: feature.id, dependency: dependency)
            }
        }
        for (name, ids) in raw.profiles {
            for id in ids where index[id] == nil {
                throw CatalogError.invalidProfile(name)
            }
        }

        let knownProfiles = FeatureCatalog.profileOrder.filter { raw.profiles[$0] != nil }
        let extraProfiles = raw.profiles.keys.filter { !FeatureCatalog.profileOrder.contains($0) }.sorted()
        let profiles = (knownProfiles + extraProfiles).map { name in
            Profile(
                id: name,
                title: FeatureCatalog.profileTitles[name] ?? name,
                featureIDs: raw.profiles[name] ?? [])
        }

        let knownCategories = FeatureCatalog.categoryOrder.filter { key in raw.features.contains { $0.category == key } }
        let extraCategories = Set(raw.features.map(\.category)).subtracting(FeatureCatalog.categoryOrder).sorted()
        let groups = (knownCategories + extraCategories).map { key in
            CategoryGroup(
                key: key,
                title: FeatureCatalog.categoryTitles[key] ?? key,
                features: raw.features.filter { $0.category == key })
        }

        self.init(
            features: raw.features,
            profiles: profiles,
            groups: groups,
            featureIndex: index,
            profileMap: raw.profiles)
    }

    private init(
        features: [FeatureDefinition],
        profiles: [Profile],
        groups: [CategoryGroup],
        featureIndex: [String: FeatureDefinition],
        profileMap: [String: [String]]
    ) {
        self.features = features
        self.profiles = profiles
        self.groups = groups
        self.featureIndex = featureIndex
        self.profileMap = profileMap
    }

    func feature(_ id: String) -> FeatureDefinition? {
        featureIndex[id]
    }

    func ordered(_ ids: Set<String>) -> [String] {
        features.map(\.id).filter { ids.contains($0) }
    }

    /// 与 build_addon.resolve_features 相同的传递闭包展开。
    func closure(of ids: some Sequence<String>) -> Set<String> {
        var selected = Set<String>()
        var stack = Array(ids)
        while let id = stack.popLast() {
            guard let feature = featureIndex[id], !selected.contains(id) else { continue }
            selected.insert(id)
            stack.append(contentsOf: feature.requires)
        }
        return selected
    }

    /// 勾选：连同依赖一起选上。取消：连同依赖它的已选功能一起取消。
    func toggle(_ id: String, in current: Set<String>) -> Set<String> {
        guard featureIndex[id] != nil else { return current }
        if !current.contains(id) {
            return closure(of: Array(current) + [id])
        }
        var removed: Set<String> = [id]
        var changed = true
        while changed {
            changed = false
            for feature in features where current.contains(feature.id) && !removed.contains(feature.id) {
                if feature.requires.contains(where: { removed.contains($0) }) {
                    removed.insert(feature.id)
                    changed = true
                }
            }
        }
        return current.subtracting(removed)
    }

    func profileSet(_ profile: Profile) -> Set<String> {
        closure(of: profile.featureIDs)
    }

    func profile(named name: String) -> Profile? {
        profiles.first { $0.id == name }
    }

    func defaultSelection() -> Set<String> {
        let ids = profileMap["full"] ?? features.map(\.id)
        return closure(of: ids)
    }

    func requiresKernelModule(_ ids: Set<String>) -> Bool {
        features.contains { ids.contains($0.id) && $0.requiresKmod }
    }

    func estimatedKB(_ ids: Set<String>) -> Int {
        features.reduce(0) { $0 + (ids.contains($1.id) ? $1.bssEstKb : 0) }
    }
}
