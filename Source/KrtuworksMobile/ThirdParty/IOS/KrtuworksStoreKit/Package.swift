// swift-tools-version:5.9
import PackageDescription

let package = Package(
    name: "KrtuworksStoreKit",
    platforms: [.iOS(.v15)],
    products: [
        .library(name: "KrtuworksStoreKit", type: .dynamic, targets: ["KrtuworksStoreKit"]),
    ],
    targets: [
        .target(name: "KrtuworksStoreKit"),
    ]
)
