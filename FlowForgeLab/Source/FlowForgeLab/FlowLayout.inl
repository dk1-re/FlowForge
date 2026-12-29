// Transforms from Lvl_ThirdPerson1, Rainidle/UEFluid2DSample 7da7ad0, MIT.
// Applies to matching local UE5.6 template geometry. No UE5.8 asset is resaved.
// Geometry indices: 0 Cube, 1 QuarterCylinder, 2 Ramp, 3 Template_Map_Floor.
// Material indices: -1 keep original, 0 ThirdPersonColWay, 1 PrototypeGrid_Gray.
struct FPreviewBlock { int32 Shape, Material; FTransform Transform; };
static const FPreviewBlock Blocks[] = {
    { 2, 0, FTransform(FRotator(0, -179.999999, 0), FVector(1800, 1200, 0), FVector(3, 4, 2)) }, // EUYEQM
    { 0, 0, FTransform(FRotator(0, 0, 0), FVector(1200, 1500, 0), FVector(6, 3, 2)) }, // WT4P72
    { 0, -1, FTransform(FRotator(0, -89.999999, 0), FVector(-1900, -1900, 200), FVector(1, 38, 2)) }, // BEA6GD
    { 1, 0, FTransform(FRotator(0, 179.999998, 0), FVector(1900, -10, 0), FVector(5, 5, 4)) }, // HS7LIK
    { 1, 0, FTransform(FRotator(0, 0, 0), FVector(10, -1900, 0), FVector(5.000005, 5.000005, 4)) }, // MMGOMJ
    { 0, 0, FTransform(FRotator(0, -89.999999, 0), FVector(1200.000007, -1500.000007, 0), FVector(3, 3, 2)) }, // EQO43K
    { 1, 0, FTransform(FRotator(0, -179.999999, 0), FVector(10, 1900, 0), FVector(5, 5, 4)) }, // OHD2X9
    { 2, 0, FTransform(FRotator(0, -269.999998, 0), FVector(1200.000015, -1800.000007, 0), FVector(3, 4, 2)) }, // I78IL0
    { 0, -1, FTransform(FRotator(0, 0, 0), FVector(1800, -2000, 0), FVector(2, 40, 2)) }, // RNQNVQ
    { 0, -1, FTransform(FRotator(0, 0, 0), FVector(1900, -2000, 200), FVector(1, 40, 2)) }, // PGAYEP
    { 3, 1, FTransform(FRotator(0, 0, 0), FVector(-170, 0, 0), FVector(4, 4, 1)) }, // R2P1ZE
    { 2, 0, FTransform(FRotator(0, -359.999997, 0), FVector(1500, -1200, 0), FVector(3, 4, 2)) }, // DNZGYM
    { 1, 0, FTransform(FRotator(0, 89.999999, 0), FVector(10, -1900, 0), FVector(5.000005, 5.000005, 4)) }, // ZWONM3
    { 0, -1, FTransform(FRotator(0, -89.999999, 0), FVector(-1800, 2000, 0), FVector(2, 36, 2)) }, // E0U8UT
    { 1, 0, FTransform(FRotator(0, -179.999999, 0), FVector(1500, 1500, 0), FVector(6, 6, 2)) }, // RBKNVH
    { 0, 0, FTransform(FRotator(0, -89.999999, 0), FVector(1500, -1200, 0), FVector(6, 3, 2)) }, // 5LMEEC
    { 1, 0, FTransform(FRotator(0, 89.999999, 0), FVector(1900, -10, 0), FVector(5, 5, 4)) }, // 5TPR8I
    { 0, -1, FTransform(FRotator(0, -89.999999, 0), FVector(-630, 110, 0), FVector(5.5, 13.5, 3.5)) }, // N6PDXA
    { 0, -1, FTransform(FRotator(0, -89.999999, 0), FVector(-1900, 2000, 200), FVector(1, 38, 2)) }, // X5MYV2
    { 1, 0, FTransform(FRotator(0, -90, 0), FVector(10, 1900, 0), FVector(5, 5, 4)) }, // 61P6KC
    { 0, -1, FTransform(FRotator(0, -89.999999, 0), FVector(-1800, -1800, 0), FVector(2, 36, 2)) }, // V0HN2O
    { 2, 0, FTransform(FRotator(0, -269.999998, 0), FVector(1200, 1500, 0), FVector(3, 4, 2)) }, // 2ASE7A
    { 0, 0, FTransform(FRotator(0, 0, 0), FVector(1500, 1200, 0), FVector(3, 3, 2)) }, // DQYVV9
    { 1, 0, FTransform(FRotator(0, -269.999998, 0), FVector(1500.000007, -1500, 0), FVector(6, 6, 2)) }, // M0I4JK
};
static const FTransform Runners[] = {
    FTransform(FRotator(-49.8487866, -334.6219312, 224.6549037), FVector(-1170, -210, 1278), FVector(1, 1, 1)), // 30LKIG
    FTransform(FRotator(0, 270, 0), FVector(940, 820, 88), FVector(1, 1, 1)), // 74GZ7L
    FTransform(FRotator(0, -50, 0), FVector(-1180, 830, 88), FVector(1, 1, 1)), // K67A69
};
static_assert(UE_ARRAY_COUNT(Blocks) == 24 && UE_ARRAY_COUNT(Runners) == 3);
