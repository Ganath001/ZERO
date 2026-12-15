#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <cstddef>
#include <initializer_list>
#include <algorithm>
typedef int32_t int32; typedef uint8_t uint8; typedef char16_t TCHAR_; typedef wchar_t TCHAR;
#define TEXT(x) L##x
#define UTF8_TO_TCHAR(x) L"x"
#define UE_ARRAY_COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define UCLASS(...)
#define GENERATED_BODY()
#define UPROPERTY(...)
#define UFUNCTION(...)
#define PI 3.14159265f
#define SCENE_QUERY_STAT(x) 0
struct FString{ std::wstring s; FString(){} FString(const TCHAR* c):s(c){} int32 Len()const{return (int32)s.size();} bool IsEmpty()const{return s.empty();} const TCHAR* operator*()const{return s.c_str();}
 template<class...A> static FString Printf(const TCHAR* f,A...a){std::wstring F(f); size_t i=0; while((i=F.find(L"%s",i))!=std::wstring::npos){F.replace(i,2,L"%ls");i+=3;} wchar_t b[512]; swprintf(b,512,F.c_str(),a...); return FString(b);} static FString FromInt(int32 v){return FString(std::to_wstring(v).c_str());} };
struct FText{ std::wstring s; static FText FromString(const FString& x){FText t; t.s=x.s; return t;} };
struct FName{ FName(){} FName(const TCHAR*){} };
struct FVector{ double X=0,Y=0,Z=0; FVector(){} FVector(double a,double b,double c):X(a),Y(b),Z(c){} double Size2D()const{return 0;} static FVector ZeroVector; static double DistSquared(const FVector&,const FVector&){return 0;} };
inline FVector FVector::ZeroVector;
struct FVector2D{ double X=0,Y=0; FVector2D(){} FVector2D(double a,double b):X(a),Y(b){} explicit FVector2D(const FVector& v):X(v.X),Y(v.Y){}
 FVector2D operator+(const FVector2D& o)const{return {X+o.X,Y+o.Y};} FVector2D operator-(const FVector2D& o)const{return {X-o.X,Y-o.Y};} FVector2D operator*(double k)const{return {X*k,Y*k};} FVector2D operator/(double k)const{return {X/k,Y/k};}
 static FVector2D ZeroVector; static double DistSquared(const FVector2D&,const FVector2D&){return 0;} };
inline FVector2D FVector2D::ZeroVector;
struct FRotator{double Pitch=0,Yaw=0,Roll=0; static FRotator ZeroRotator;};
struct FLinearColor{ float R=0,G=0,B=0,A=1; FLinearColor(){} FLinearColor(float r,float g,float b,float a=1):R(r),G(g),B(b),A(a){} static const FLinearColor White; };
struct FMath{ template<class T> static T Clamp(T v,T a,T b){return v<a?a:v>b?b:v;} template<class T> static T Max(T a,T b){return a>b?a:b;} template<class T> static T Min(T a,T b){return a<b?a:b;}
 static float Sin(float x){return sinf(x);} static float Cos(float x){return cosf(x);} static float Abs(float x){return fabsf(x);} static float Pow(float a,float b){return powf(a,b);} static float Sqrt(float x){return sqrtf(x);}
 template<class T> static T Square(T x){return x*x;} static int32 CeilToInt(float x){return (int32)ceilf(x);} static float RoundToFloat(float x){return roundf(x);}
 static float FInterpTo(float a,float b,float d,float s){float t=std::min(1.f,d*s);return a+(b-a)*t;} static float FInterpConstantTo(float a,float,float,float){return a;} static float DegreesToRadians(double x){return (float)x;}
 static FLinearColor Lerp(const FLinearColor& a,const FLinearColor& b,float t){return FLinearColor(a.R+(b.R-a.R)*t,a.G+(b.G-a.G)*t,a.B+(b.B-a.B)*t,a.A+(b.A-a.A)*t);} };
template<class T> struct TArray{ std::vector<T> v; int32 Num()const{return (int32)v.size();} void SetNum(int32 n){v.resize(n);} void SetNumZeroed(int32 n){v.resize(n);} T& operator[](int32 i){return v[i];} const T& operator[](int32 i)const{return v[i];}
 void Insert(const T& x,int32 i){v.insert(v.begin()+i,x);} void Add(const T& x){v.push_back(x);} template<class P> void RemoveAll(P p){v.erase(std::remove_if(v.begin(),v.end(),p),v.end());} void Reset(){v.clear();}
 auto begin(){return v.begin();} auto end(){return v.end();} auto begin()const{return v.begin();} auto end()const{return v.end();} };
template<> struct TArray<bool>{ std::vector<char> v; int32 Num()const{return (int32)v.size();} void SetNum(int32 n){v.resize(n);} char& operator[](int32 i){return v[i];} };
template<class T> struct TObjectPtr{ T* p=nullptr; TObjectPtr(){} TObjectPtr(T* x):p(x){} operator T*()const{return p;} T* operator->()const{return p;} T* Get()const{return p;} explicit operator bool()const{return p;} };
template<class T> struct TWeakObjectPtr{ T* p=nullptr; T* Get()const{return p;} };
template<class T> struct TSubclassOf{ TSubclassOf(){} TSubclassOf(void*){} };
template<class T> struct TSharedRef{ T* p; T* operator->()const{return p;} };
struct FCString{ static int32 Strlen(const TCHAR* s){return (int32)wcslen(s);} };
class UObject{ public: virtual ~UObject(){} class UWorld* GetWorld()const; template<class T> bool IsA()const{return false;} bool IsA(void*)const{return false;} static void* StaticClass(){return nullptr;} };
template<class T> T* Cast(void*){return nullptr;}
template<class T> T* LoadObject(void*,const TCHAR*){return nullptr;}
