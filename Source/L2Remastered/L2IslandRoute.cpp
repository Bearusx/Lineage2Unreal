#include "L2IslandRoute.h"

namespace L2IslandRoute
{
struct FTile
{
    TArray<uint8> Data;
    TArray<int32> Blocks;
    int32 Read(int32 At) const
    {
        return int16(uint16(Data[At]) | uint16(Data[At + 1]) << 8);
    }
    bool Load(int X, int Y)
    {
        FString File = FPaths::ProjectContentDir() / FString::Printf(TEXT("L2/PlayerData/Geo/%d_%d_conv.dat"), X, Y);
        if (!FFileHelper::LoadFileToArray(Data, *File) || Data.Num() < 18 || Data[0] != X || Data[1] != Y)
            return false;
        int32 At = 18;
        for (int I = 0; I < 65536; I++)
        {
            if (At + 2 > Data.Num())
                return false;
            Blocks.Add(At);
            int Kind = Read(At);
            At += 2;
            if (Kind == 0)
                At += 4;
            else if (Kind == 64)
                At += 128;
            else
                for (int J = 0; J < 64; J++)
                {
                    if (At + 2 > Data.Num() || Read(At) < 1)
                        return false;
                    At += 2 + 2 * Read(At);
                }
        }
        return At == Data.Num();
    }
    bool Floor(int X, int Y, int& Height, int& Mask) const
    {
        int At = Blocks[(X / 8) * 256 + Y / 8];
        int Kind = Read(At);
        At += 2;
        if (!Kind)
        {
            Height = Read(At);
            Mask = 15;
            return true;
        }
        int Cell = (X % 8) * 8 + Y % 8;
        int Count = 1;
        if (Kind == 64)
            At += Cell * 2;
        else
        {
            for (int I = 0; I < Cell; ++I)
                At += 2 + 2 * Read(At);
            Count = Read(At);
            At += 2;
        }
        int Closest = MAX_int32, Best = 0;
        for (int I = 0; I < Count; ++I)
        {
            int Word = Read(At + I * 2);
            int Z = (Word & ~15) / 2;
            if (FMath::Abs(Z - Height) < Closest)
            {
                Closest = FMath::Abs(Z - Height);
                Best = Z;
                Mask = Word & 15;
            }
        }
        Height = Best;
        return true;
    }
};

static bool Sample(FIntVector& P, int& Mask)
{
    static TMap<int, FTile> Tiles;
    int X = P.X + 8192, Y = P.Y - 12288;
    if (X < 0 || Y < 0 || X >= 4096 || Y >= 4096)
        return false;
    int Key = X / 2048 * 2 + Y / 2048;
    if (!Tiles.Contains(Key))
    {
        FTile T;
        if (!T.Load(16 + X / 2048, 24 + Y / 2048))
            return false;
        Tiles.Add(Key, MoveTemp(T));
    }
    return Tiles[Key].Floor(X % 2048, Y % 2048, P.Z, Mask);
}

static bool Step(FIntVector From, int DX, int DY, FIntVector& To)
{
    int A = 0, B = 0;
    if (!Sample(From, A))
        return false;
    To = From + FIntVector(DX, DY, 0);
    if (!Sample(To, B) || FMath::Abs(To.Z - From.Z) > 32)
        return false;
    const int Out = DX > 0 ? 1 : DX < 0 ? 2 : DY > 0 ? 4 : 8;
    const int In = DX > 0 ? 2 : DX < 0 ? 1 : DY > 0 ? 8 : 4;
    return (A & Out) && (B & In);
}
static bool Cross(FIntVector P, int X, int Y, FIntVector& Next)
{
    if (!X || !Y)
        return Step(P, X, Y, Next);
    FIntVector A, B, Alt;
    return Step(P, X, 0, A) && Step(P, 0, Y, B) && Step(A, 0, Y, Next) && Step(B, X, 0, Alt) && Next == Alt;
}

// Walk grid boundaries in ray order. Exact corner hits must pass both sides.
// Keep the endpoint offsets so off-centre clicks don't cross a blocked edge.
static bool Clear(FIntVector P, FIntVector End, FVector A, FVector B)
{
    const int X = FMath::Sign(End.X - P.X), Y = FMath::Sign(End.Y - P.Y);
    const double DX = FMath::Abs(B.X - A.X), DY = FMath::Abs(B.Y - A.Y);
    while (P.X != End.X || P.Y != End.Y)
    {
        const double TX = FMath::Abs((P.X + (X > 0)) * 64. - A.X) * DY;
        const double TY = FMath::Abs((P.Y + (Y > 0)) * 64. - A.Y) * DX;
        const bool StepX = P.X != End.X && (P.Y == End.Y || TX <= TY);
        const bool StepY = P.Y != End.Y && (P.X == End.X || TY <= TX);
        FIntVector Next;
        if (!Cross(P, StepX ? X : 0, StepY ? Y : 0, Next))
            return false;
        P = Next;
    }
    return P == End;
}
struct FEntry
{
    FIntVector P;
    int G, F;
    bool operator<(const FEntry& Other) const
    {
        return F == Other.F ? G > Other.G : F < Other.F;
    }
};
bool Find(const FVector& Feet, const FVector& Goal, TArray<FVector>& Path)
{
    Path.Reset();
    // Use the nearest server layer to the observed ground, with the island's measured bias.
    auto Cell = [](FVector V) {
        return FIntVector(FMath::FloorToInt(V.X / 64), FMath::FloorToInt(V.Y / 64), FMath::RoundToInt(V.Z / 4) + 29);
    };
    FIntVector Start = Cell(Feet), End = Cell(Goal);
    int Mask = 0;
    if (!Sample(Start, Mask) || !Sample(End, Mask) || FMath::Abs(End.Z - Cell(Goal).Z) > 40 ||
        FMath::Abs(Start.Z - Cell(Feet).Z) > 40)
        return false;
    if (Clear(Start, End, Feet, Goal))
    {
        Path.Add(Goal);
        return true;
    }
    auto Estimate = [End](FIntVector V) {
        int X = FMath::Abs(V.X - End.X), Y = FMath::Abs(V.Y - End.Y);
        return 10 * FMath::Max(X, Y) + 4 * FMath::Min(X, Y);
    };
    TArray<FEntry> Open;
    TMap<FIntVector, int> Cost;
    TMap<FIntVector, FIntVector> Parent;
    Cost.Add(Start, 0);
    Open.HeapPush(FEntry{Start, 0, Estimate(Start)});
    int Budget = 8192;
    while (!Open.IsEmpty() && Budget-- > 0)
    {
        FEntry E;
        Open.HeapPop(E, EAllowShrinking::No);
        if (Cost[E.P] != E.G)
            continue;
        if (E.P == End)
        {
            TArray<FIntVector> Cells;
            for (FIntVector P = End; P != Start; P = Parent[P])
                Cells.Add(P);
            Cells.Add(Start);
            auto Point = [&](int I) {
                if (I == 0)
                    return Goal;
                if (I == Cells.Num() - 1)
                    return Feet;
                const auto& P = Cells[I];
                return FVector(P.X * 64 + 32, P.Y * 64 + 32, (P.Z - 29) * 4);
            };
            // The controller pops from the end. Bound lookahead on winding routes.
            Path.Add(Goal);
            for (int I = 0; I < Cells.Num() - 1;)
            {
                int J = FMath::Min(I + 24, Cells.Num() - 1);
                while (J > I + 1 && !Clear(Cells[J], Cells[I], Point(J), Point(I)))
                    --J;
                if (J < Cells.Num() - 1)
                    Path.Add(Point(J));
                I = J;
            }
            return true;
        }
        for (int X = -1; X <= 1; X++)
            for (int Y = -1; Y <= 1; Y++)
            {
                if (!X && !Y)
                    continue;
                FIntVector Next;
                if (!Cross(E.P, X, Y, Next))
                    continue;
                int G = E.G + (X && Y ? 14 : 10);
                const int* Old = Cost.Find(Next);
                if (Old && *Old <= G)
                    continue;
                Parent.Add(Next, E.P);
                Cost.Add(Next, G);
                Open.HeapPush(FEntry{Next, G, G + Estimate(Next)});
            }
    }
    return false;
}
} // namespace L2IslandRoute
