#ifndef __DXC_ISENSE__
#define __DXC_ISENSE__

#include "dxcapi.h"
#ifndef _WIN32
#include "Support/WinAdapter.h"
#endif

typedef enum DxcGlobalOptions
{
  DxcGlobalOpt_None = 0x0,
  DxcGlobalOpt_ThreadBackgroundPriorityForIndexing = 0x1,
  DxcGlobalOpt_ThreadBackgroundPriorityForEditing = 0x2,
  DxcGlobalOpt_ThreadBackgroundPriorityForAll =
    DxcGlobalOpt_ThreadBackgroundPriorityForIndexing | DxcGlobalOpt_ThreadBackgroundPriorityForEditing
} DxcGlobalOptions;

typedef enum DxcTokenKind
{
  DxcTokenKind_Punctuation = 0, 
  DxcTokenKind_Keyword = 1,     
  DxcTokenKind_Identifier = 2,  
  DxcTokenKind_Literal = 3,     
  DxcTokenKind_Comment = 4,     
  DxcTokenKind_Unknown = 5,     
  DxcTokenKind_BuiltInType = 6, 
} DxcTokenKind;

typedef enum DxcTypeKind
{
  DxcTypeKind_Invalid = 0, 
  DxcTypeKind_Unexposed = 1, 
  
  DxcTypeKind_Void = 2,
  DxcTypeKind_Bool = 3,
  DxcTypeKind_Char_U = 4,
  DxcTypeKind_UChar = 5,
  DxcTypeKind_Char16 = 6,
  DxcTypeKind_Char32 = 7,
  DxcTypeKind_UShort = 8,
  DxcTypeKind_UInt = 9,
  DxcTypeKind_ULong = 10,
  DxcTypeKind_ULongLong = 11,
  DxcTypeKind_UInt128 = 12,
  DxcTypeKind_Char_S = 13,
  DxcTypeKind_SChar = 14,
  DxcTypeKind_WChar = 15,
  DxcTypeKind_Short = 16,
  DxcTypeKind_Int = 17,
  DxcTypeKind_Long = 18,
  DxcTypeKind_LongLong = 19,
  DxcTypeKind_Int128 = 20,
  DxcTypeKind_Float = 21,
  DxcTypeKind_Double = 22,
  DxcTypeKind_LongDouble = 23,
  DxcTypeKind_NullPtr = 24,
  DxcTypeKind_Overload = 25,
  DxcTypeKind_Dependent = 26,
  DxcTypeKind_ObjCId = 27,
  DxcTypeKind_ObjCClass = 28,
  DxcTypeKind_ObjCSel = 29,
  DxcTypeKind_FirstBuiltin = DxcTypeKind_Void,
  DxcTypeKind_LastBuiltin = DxcTypeKind_ObjCSel,

  DxcTypeKind_Complex = 100,
  DxcTypeKind_Pointer = 101,
  DxcTypeKind_BlockPointer = 102,
  DxcTypeKind_LValueReference = 103,
  DxcTypeKind_RValueReference = 104,
  DxcTypeKind_Record = 105,
  DxcTypeKind_Enum = 106,
  DxcTypeKind_Typedef = 107,
  DxcTypeKind_ObjCInterface = 108,
  DxcTypeKind_ObjCObjectPointer = 109,
  DxcTypeKind_FunctionNoProto = 110,
  DxcTypeKind_FunctionProto = 111,
  DxcTypeKind_ConstantArray = 112,
  DxcTypeKind_Vector = 113,
  DxcTypeKind_IncompleteArray = 114,
  DxcTypeKind_VariableArray = 115,
  DxcTypeKind_DependentSizedArray = 116,
  DxcTypeKind_MemberPointer = 117
} DxcTypeKind;

typedef enum DxcDiagnosticSeverity
{
  
  DxcDiagnostic_Ignored = 0,

  DxcDiagnostic_Note = 1,

  DxcDiagnostic_Warning = 2,

  DxcDiagnostic_Error = 3,

  DxcDiagnostic_Fatal = 4

} DxcDiagnosticSeverity;

typedef enum DxcDiagnosticDisplayOptions
{
  
  DxcDiagnostic_DisplaySourceLocation = 0x01,

  DxcDiagnostic_DisplayColumn = 0x02,

  DxcDiagnostic_DisplaySourceRanges = 0x04,

  DxcDiagnostic_DisplayOption = 0x08,

  DxcDiagnostic_DisplayCategoryId = 0x10,

  DxcDiagnostic_DisplayCategoryName = 0x20,

  DxcDiagnostic_DisplaySeverity = 0x200
} DxcDiagnosticDisplayOptions;

typedef enum DxcTranslationUnitFlags
{
  
  DxcTranslationUnitFlags_None = 0x0,

  DxcTranslationUnitFlags_DetailedPreprocessingRecord = 0x01,

  DxcTranslationUnitFlags_Incomplete = 0x02,

  DxcTranslationUnitFlags_PrecompiledPreamble = 0x04,

  DxcTranslationUnitFlags_CacheCompletionResults = 0x08,

  DxcTranslationUnitFlags_ForSerialization = 0x10,

  DxcTranslationUnitFlags_CXXChainedPCH = 0x20,

  DxcTranslationUnitFlags_SkipFunctionBodies = 0x40,

  DxcTranslationUnitFlags_IncludeBriefCommentsInCodeCompletion = 0x80,

  DxcTranslationUnitFlags_UseCallerThread = 0x800
} DxcTranslationUnitFlags;

typedef enum DxcCursorFormatting
{
  DxcCursorFormatting_Default = 0x0,             
  DxcCursorFormatting_UseLanguageOptions = 0x1,  
  DxcCursorFormatting_SuppressSpecifiers = 0x2,  
  DxcCursorFormatting_SuppressTagKeyword = 0x4,  
  DxcCursorFormatting_IncludeNamespaceKeyword = 0x8,  
} DxcCursorFormatting;

enum DxcCursorKind {
  
  DxcCursor_UnexposedDecl = 1, 
  DxcCursor_StructDecl = 2, 
  DxcCursor_UnionDecl = 3, 
  DxcCursor_ClassDecl = 4, 
  DxcCursor_EnumDecl = 5, 
  DxcCursor_FieldDecl = 6, 
  DxcCursor_EnumConstantDecl = 7, 
  DxcCursor_FunctionDecl = 8, 
  DxcCursor_VarDecl = 9, 
  DxcCursor_ParmDecl = 10, 
  DxcCursor_ObjCInterfaceDecl = 11, 
  DxcCursor_ObjCCategoryDecl = 12, 
  DxcCursor_ObjCProtocolDecl = 13, 
  DxcCursor_ObjCPropertyDecl = 14, 
  DxcCursor_ObjCIvarDecl = 15, 
  DxcCursor_ObjCInstanceMethodDecl = 16, 
  DxcCursor_ObjCClassMethodDecl = 17, 
  DxcCursor_ObjCImplementationDecl = 18, 
  DxcCursor_ObjCCategoryImplDecl = 19, 
  DxcCursor_TypedefDecl = 20, 
  DxcCursor_CXXMethod = 21, 
  DxcCursor_Namespace = 22, 
  DxcCursor_LinkageSpec = 23, 
  DxcCursor_Constructor = 24, 
  DxcCursor_Destructor = 25, 
  DxcCursor_ConversionFunction = 26, 
  DxcCursor_TemplateTypeParameter = 27, 
  DxcCursor_NonTypeTemplateParameter = 28, 
  DxcCursor_TemplateTemplateParameter = 29, 
  DxcCursor_FunctionTemplate = 30, 
  DxcCursor_ClassTemplate = 31, 
  DxcCursor_ClassTemplatePartialSpecialization = 32, 
  DxcCursor_NamespaceAlias = 33, 
  DxcCursor_UsingDirective = 34, 
  DxcCursor_UsingDeclaration = 35, 
  DxcCursor_TypeAliasDecl = 36, 
  DxcCursor_ObjCSynthesizeDecl = 37, 
  DxcCursor_ObjCDynamicDecl = 38, 
  DxcCursor_CXXAccessSpecifier = 39, 

  DxcCursor_FirstDecl = DxcCursor_UnexposedDecl,
  DxcCursor_LastDecl = DxcCursor_CXXAccessSpecifier,

  DxcCursor_FirstRef = 40, 
  DxcCursor_ObjCSuperClassRef = 40,
  DxcCursor_ObjCProtocolRef = 41,
  DxcCursor_ObjCClassRef = 42,
  
  DxcCursor_TypeRef = 43, 
  DxcCursor_CXXBaseSpecifier = 44,
  DxcCursor_TemplateRef = 45, 
  DxcCursor_NamespaceRef = 46, 
  DxcCursor_MemberRef = 47, 
  
  DxcCursor_LabelRef = 48, 

  DxcCursor_OverloadedDeclRef = 49,
  DxcCursor_VariableRef = 50, 

  DxcCursor_LastRef = DxcCursor_VariableRef,

  DxcCursor_FirstInvalid = 70,
  DxcCursor_InvalidFile = 70,
  DxcCursor_NoDeclFound = 71,
  DxcCursor_NotImplemented = 72,
  DxcCursor_InvalidCode = 73,
  DxcCursor_LastInvalid = DxcCursor_InvalidCode,

  DxcCursor_FirstExpr = 100,

  DxcCursor_UnexposedExpr = 100, 
  DxcCursor_DeclRefExpr = 101, 
  DxcCursor_MemberRefExpr = 102, 
  DxcCursor_CallExpr = 103, 
  DxcCursor_ObjCMessageExpr = 104, 
  DxcCursor_BlockExpr = 105, 
  DxcCursor_IntegerLiteral = 106, 
  DxcCursor_FloatingLiteral = 107, 
  DxcCursor_ImaginaryLiteral = 108, 
  DxcCursor_StringLiteral = 109, 
  DxcCursor_CharacterLiteral = 110, 
  DxcCursor_ParenExpr = 111, 
  DxcCursor_UnaryOperator = 112, 
  DxcCursor_ArraySubscriptExpr = 113, 
  DxcCursor_BinaryOperator = 114, 
  DxcCursor_CompoundAssignOperator = 115, 
  DxcCursor_ConditionalOperator = 116, 
  DxcCursor_CStyleCastExpr = 117, 
  DxcCursor_CompoundLiteralExpr = 118, 
  DxcCursor_InitListExpr = 119, 
  DxcCursor_AddrLabelExpr = 120, 
  DxcCursor_StmtExpr = 121, 
  DxcCursor_GenericSelectionExpr = 122, 

  DxcCursor_GNUNullExpr = 123,
  DxcCursor_CXXStaticCastExpr = 124, 
  DxcCursor_CXXDynamicCastExpr = 125, 
  DxcCursor_CXXReinterpretCastExpr = 126, 
  DxcCursor_CXXConstCastExpr = 127, 

  DxcCursor_CXXFunctionalCastExpr = 128,
  DxcCursor_CXXTypeidExpr = 129, 
  DxcCursor_CXXBoolLiteralExpr = 130, 
  DxcCursor_CXXNullPtrLiteralExpr = 131, 
  DxcCursor_CXXThisExpr = 132, 
  DxcCursor_CXXThrowExpr = 133, 
  DxcCursor_CXXNewExpr = 134, 
  DxcCursor_CXXDeleteExpr = 135, 
  DxcCursor_UnaryExpr = 136, 
  DxcCursor_ObjCStringLiteral = 137, 
  DxcCursor_ObjCEncodeExpr = 138, 
  DxcCursor_ObjCSelectorExpr = 139, 
  DxcCursor_ObjCProtocolExpr = 140, 

  DxcCursor_ObjCBridgedCastExpr = 141,

  DxcCursor_PackExpansionExpr = 142,

  DxcCursor_SizeOfPackExpr = 143,

  DxcCursor_LambdaExpr = 144,
  DxcCursor_ObjCBoolLiteralExpr = 145, 
  DxcCursor_ObjCSelfExpr = 146, 
  DxcCursor_LastExpr = DxcCursor_ObjCSelfExpr,

  DxcCursor_FirstStmt = 200,
  
  DxcCursor_UnexposedStmt = 200,

  DxcCursor_LabelStmt = 201,
  DxcCursor_CompoundStmt = 202, 
  DxcCursor_CaseStmt = 203, 
  DxcCursor_DefaultStmt = 204, 
  DxcCursor_IfStmt = 205, 
  DxcCursor_SwitchStmt = 206, 
  DxcCursor_WhileStmt = 207, 
  DxcCursor_DoStmt = 208, 
  DxcCursor_ForStmt = 209, 
  DxcCursor_GotoStmt = 210, 
  DxcCursor_IndirectGotoStmt = 211, 
  DxcCursor_ContinueStmt = 212, 
  DxcCursor_BreakStmt = 213, 
  DxcCursor_ReturnStmt = 214, 
  DxcCursor_GCCAsmStmt = 215, 
  DxcCursor_AsmStmt = DxcCursor_GCCAsmStmt,

  DxcCursor_ObjCAtTryStmt = 216, 
  DxcCursor_ObjCAtCatchStmt = 217, 
  DxcCursor_ObjCAtFinallyStmt = 218, 
  DxcCursor_ObjCAtThrowStmt = 219, 
  DxcCursor_ObjCAtSynchronizedStmt = 220, 
  DxcCursor_ObjCAutoreleasePoolStmt = 221, 
  DxcCursor_ObjCForCollectionStmt = 222, 

  DxcCursor_CXXCatchStmt = 223, 
  DxcCursor_CXXTryStmt = 224, 
  DxcCursor_CXXForRangeStmt = 225, 

  DxcCursor_SEHTryStmt = 226, 
  DxcCursor_SEHExceptStmt = 227, 
  DxcCursor_SEHFinallyStmt = 228, 

  DxcCursor_MSAsmStmt = 229, 
  DxcCursor_NullStmt = 230, 
  DxcCursor_DeclStmt = 231, 
  DxcCursor_OMPParallelDirective = 232, 
  DxcCursor_OMPSimdDirective = 233,  
  DxcCursor_OMPForDirective = 234,  
  DxcCursor_OMPSectionsDirective = 235,  
  DxcCursor_OMPSectionDirective = 236,  
  DxcCursor_OMPSingleDirective = 237,  
  DxcCursor_OMPParallelForDirective = 238,  
  DxcCursor_OMPParallelSectionsDirective = 239,  
  DxcCursor_OMPTaskDirective = 240,  
  DxcCursor_OMPMasterDirective = 241,  
  DxcCursor_OMPCriticalDirective = 242,  
  DxcCursor_OMPTaskyieldDirective = 243,  
  DxcCursor_OMPBarrierDirective = 244,  
  DxcCursor_OMPTaskwaitDirective = 245,  
  DxcCursor_OMPFlushDirective = 246,  
  DxcCursor_SEHLeaveStmt = 247,  
  DxcCursor_OMPOrderedDirective = 248,  
  DxcCursor_OMPAtomicDirective = 249,  
  DxcCursor_OMPForSimdDirective = 250,  
  DxcCursor_OMPParallelForSimdDirective = 251,  
  DxcCursor_OMPTargetDirective = 252,  
  DxcCursor_OMPTeamsDirective = 253,  
  DxcCursor_OMPTaskgroupDirective = 254,  
  DxcCursor_OMPCancellationPointDirective = 255,  
  DxcCursor_OMPCancelDirective = 256,  
  DxcCursor_LastStmt = DxcCursor_OMPCancelDirective,

  DxcCursor_TranslationUnit = 300, 

  DxcCursor_FirstAttr = 400,
  
  DxcCursor_UnexposedAttr = 400,

  DxcCursor_IBActionAttr = 401,
  DxcCursor_IBOutletAttr = 402,
  DxcCursor_IBOutletCollectionAttr = 403,
  DxcCursor_CXXFinalAttr = 404,
  DxcCursor_CXXOverrideAttr = 405,
  DxcCursor_AnnotateAttr = 406,
  DxcCursor_AsmLabelAttr = 407,
  DxcCursor_PackedAttr = 408,
  DxcCursor_PureAttr = 409,
  DxcCursor_ConstAttr = 410,
  DxcCursor_NoDuplicateAttr = 411,
  DxcCursor_CUDAConstantAttr = 412,
  DxcCursor_CUDADeviceAttr = 413,
  DxcCursor_CUDAGlobalAttr = 414,
  DxcCursor_CUDAHostAttr = 415,
  DxcCursor_CUDASharedAttr = 416,
  DxcCursor_LastAttr = DxcCursor_CUDASharedAttr,

  DxcCursor_PreprocessingDirective = 500,
  DxcCursor_MacroDefinition = 501,
  DxcCursor_MacroExpansion = 502,
  DxcCursor_MacroInstantiation = DxcCursor_MacroExpansion,
  DxcCursor_InclusionDirective = 503,
  DxcCursor_FirstPreprocessing = DxcCursor_PreprocessingDirective,
  DxcCursor_LastPreprocessing = DxcCursor_InclusionDirective,

  DxcCursor_ModuleImportDecl = 600,
  DxcCursor_FirstExtraDecl = DxcCursor_ModuleImportDecl,
  DxcCursor_LastExtraDecl = DxcCursor_ModuleImportDecl
};

enum DxcCursorKindFlags
{
  DxcCursorKind_None = 0,
  DxcCursorKind_Declaration = 0x1,
  DxcCursorKind_Reference = 0x2,
  DxcCursorKind_Expression = 0x4,
  DxcCursorKind_Statement = 0x8,
  DxcCursorKind_Attribute = 0x10,
  DxcCursorKind_Invalid = 0x20,
  DxcCursorKind_TranslationUnit = 0x40,
  DxcCursorKind_Preprocessing = 0x80,
  DxcCursorKind_Unexposed = 0x100,
};

enum DxcCodeCompleteFlags
{
  DxcCodeCompleteFlags_None = 0,
  DxcCodeCompleteFlags_IncludeMacros = 0x1,
  DxcCodeCompleteFlags_IncludeCodePatterns = 0x2,
  DxcCodeCompleteFlags_IncludeBriefComments = 0x4,
};

enum DxcCompletionChunkKind
{
  DxcCompletionChunk_Optional = 0,
  DxcCompletionChunk_TypedText = 1,
  DxcCompletionChunk_Text = 2,
  DxcCompletionChunk_Placeholder = 3,
  DxcCompletionChunk_Informative = 4,
  DxcCompletionChunk_CurrentParameter = 5,
  DxcCompletionChunk_LeftParen = 6,
  DxcCompletionChunk_RightParen = 7,
  DxcCompletionChunk_LeftBracket = 8,
  DxcCompletionChunk_RightBracket = 9,
  DxcCompletionChunk_LeftBrace = 10,
  DxcCompletionChunk_RightBrace = 11,
  DxcCompletionChunk_LeftAngle = 12,
  DxcCompletionChunk_RightAngle = 13,
  DxcCompletionChunk_Comma = 14,
  DxcCompletionChunk_ResultType = 15,
  DxcCompletionChunk_Colon = 16,
  DxcCompletionChunk_SemiColon = 17,
  DxcCompletionChunk_Equal = 18,
  DxcCompletionChunk_HorizontalSpace = 19,
  DxcCompletionChunk_VerticalSpace = 20,
};

struct IDxcCursor;
struct IDxcDiagnostic;
struct IDxcFile;
struct IDxcInclusion;
struct IDxcIntelliSense;
struct IDxcIndex;
struct IDxcSourceLocation;
struct IDxcSourceRange;
struct IDxcToken;
struct IDxcTranslationUnit;
struct IDxcType;
struct IDxcUnsavedFile;
struct IDxcCodeCompleteResults;
struct IDxcCompletionResult;
struct IDxcCompletionString;

CROSS_PLATFORM_UUIDOF(IDxcCursor, "1467b985-288d-4d2a-80c1-ef89c42c40bc")
struct IDxcCursor : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetExtent(_Outptr_result_nullonfailure_ IDxcSourceRange** pRange) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLocation(_Outptr_result_nullonfailure_ IDxcSourceLocation** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetKind(_Out_ DxcCursorKind* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetKindFlags(_Out_ DxcCursorKindFlags* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSemanticParent(_Outptr_result_nullonfailure_ IDxcCursor** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLexicalParent(_Outptr_result_nullonfailure_ IDxcCursor** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCursorType(_Outptr_result_nullonfailure_ IDxcType** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetNumArguments(_Out_ int* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetArgumentAt(int index, _Outptr_result_nullonfailure_ IDxcCursor** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetReferencedCursor(_Outptr_result_nullonfailure_ IDxcCursor** pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE GetDefinitionCursor(_Outptr_result_nullonfailure_ IDxcCursor** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE FindReferencesInFile(
    _In_ IDxcFile* file, unsigned skip, unsigned top,
    _Out_ unsigned* pResultLength, _Outptr_result_buffer_maybenull_(*pResultLength) IDxcCursor*** pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE GetSpelling(_Outptr_result_maybenull_ LPSTR* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE IsEqualTo(_In_ IDxcCursor* other, _Out_ BOOL* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE IsNull(_Out_ BOOL* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE IsDefinition(_Out_ BOOL* pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE GetDisplayName(_Out_ BSTR* pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE GetQualifiedName(BOOL includeTemplateArgs, _Outptr_result_maybenull_ BSTR* pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE GetFormattedName(DxcCursorFormatting formatting , _Outptr_result_maybenull_ BSTR* pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE GetChildren(
    unsigned skip, unsigned top,
    _Out_ unsigned* pResultLength, _Outptr_result_buffer_maybenull_(*pResultLength) IDxcCursor*** pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE GetSnappedChild(_In_ IDxcSourceLocation* location, _Outptr_result_maybenull_ IDxcCursor** pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcDiagnostic, "4f76b234-3659-4d33-99b0-3b0db994b564")
struct IDxcDiagnostic : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE FormatDiagnostic(
    DxcDiagnosticDisplayOptions options,
    _Outptr_result_maybenull_ LPSTR* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSeverity(_Out_ DxcDiagnosticSeverity* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLocation(_Outptr_result_nullonfailure_ IDxcSourceLocation** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSpelling(_Outptr_result_maybenull_ LPSTR* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCategoryText(_Outptr_result_maybenull_ LPSTR* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetNumRanges(_Out_ unsigned* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetRangeAt(unsigned index, _Outptr_result_nullonfailure_ IDxcSourceRange** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetNumFixIts(_Out_ unsigned* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFixItAt(unsigned index,
    _Outptr_result_nullonfailure_ IDxcSourceRange** pReplacementRange, _Outptr_result_maybenull_ LPSTR* pText) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcFile, "bb2fca9e-1478-47ba-b08c-2c502ada4895")
struct IDxcFile : public IUnknown
{
  
  virtual HRESULT STDMETHODCALLTYPE GetName(_Outptr_result_maybenull_ LPSTR* pResult) = 0;
  
  virtual HRESULT STDMETHODCALLTYPE IsEqualTo(_In_ IDxcFile* other, _Out_ BOOL* pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcInclusion, "0c364d65-df44-4412-888e-4e552fc5e3d6")
struct IDxcInclusion : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetIncludedFile(_Outptr_result_nullonfailure_ IDxcFile** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetStackLength(_Out_ unsigned *pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetStackItem(unsigned index, _Outptr_result_nullonfailure_ IDxcSourceLocation **pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcIntelliSense, "b1f99513-46d6-4112-8169-dd0d6053f17d")
struct IDxcIntelliSense : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE CreateIndex(_Outptr_result_nullonfailure_ IDxcIndex** index) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetNullLocation(_Outptr_result_nullonfailure_ IDxcSourceLocation** location) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetNullRange(_Outptr_result_nullonfailure_ IDxcSourceRange** location) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetRange(
    _In_ IDxcSourceLocation* start,
    _In_ IDxcSourceLocation* end,
    _Outptr_result_nullonfailure_ IDxcSourceRange** location) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDefaultDiagnosticDisplayOptions(
    _Out_ DxcDiagnosticDisplayOptions* pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDefaultEditingTUOptions(_Out_ DxcTranslationUnitFlags* pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateUnsavedFile(_In_ LPCSTR fileName, _In_ LPCSTR contents, unsigned contentLength, _Outptr_result_nullonfailure_ IDxcUnsavedFile** pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcIndex, "937824a0-7f5a-4815-9ba7-7fc0424f4173")
struct IDxcIndex : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE SetGlobalOptions(DxcGlobalOptions options) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetGlobalOptions(_Out_ DxcGlobalOptions* options) = 0;
  virtual HRESULT STDMETHODCALLTYPE ParseTranslationUnit(
      _In_z_ const char *source_filename,
      _In_count_(num_command_line_args) const char * const *command_line_args,
      int num_command_line_args,
      _In_count_(num_unsaved_files) IDxcUnsavedFile** unsaved_files,
      unsigned num_unsaved_files,
      DxcTranslationUnitFlags options,
      _Out_ IDxcTranslationUnit** pTranslationUnit) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcSourceLocation, "8e7ddf1c-d7d3-4d69-b286-85fccba1e0cf")
struct IDxcSourceLocation : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE IsEqualTo(_In_ IDxcSourceLocation* other, _Out_ BOOL* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSpellingLocation(
    _Outptr_opt_ IDxcFile** pFile,
    _Out_opt_ unsigned* pLine,
    _Out_opt_ unsigned* pCol,
    _Out_opt_ unsigned* pOffset) = 0;
  virtual HRESULT STDMETHODCALLTYPE IsNull(_Out_ BOOL* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPresumedLocation(
    _Outptr_opt_ LPSTR* pFilename,
    _Out_opt_ unsigned* pLine,
    _Out_opt_ unsigned* pCol) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcSourceRange, "f1359b36-a53f-4e81-b514-b6b84122a13f")
struct IDxcSourceRange : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE IsNull(_Out_ BOOL* pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetStart(_Out_ IDxcSourceLocation** pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetEnd(_Out_ IDxcSourceLocation** pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetOffsets(_Out_ unsigned* startOffset, _Out_ unsigned* endOffset) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcToken, "7f90b9ff-a275-4932-97d8-3cfd234482a2")
struct IDxcToken : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetKind(_Out_ DxcTokenKind* pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLocation(_Out_ IDxcSourceLocation** pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetExtent(_Out_ IDxcSourceRange** pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSpelling(_Out_ LPSTR* pValue) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcTranslationUnit, "9677dee0-c0e5-46a1-8b40-3db3168be63d")
struct IDxcTranslationUnit : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetCursor(_Out_ IDxcCursor** pCursor) = 0;
  virtual HRESULT STDMETHODCALLTYPE Tokenize(
    _In_ IDxcSourceRange* range,
    _Outptr_result_buffer_maybenull_(*pTokenCount) IDxcToken*** pTokens,
    _Out_ unsigned* pTokenCount) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLocation(
    _In_ IDxcFile* file,
    unsigned line, unsigned column,
    _Outptr_result_nullonfailure_ IDxcSourceLocation** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetNumDiagnostics(_Out_ unsigned* pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDiagnostic(unsigned index, _Outptr_result_nullonfailure_ IDxcDiagnostic** pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFile(_In_ const char* name, _Outptr_result_nullonfailure_ IDxcFile** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFileName(_Outptr_result_maybenull_ LPSTR* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE Reparse(
    _In_count_(num_unsaved_files) IDxcUnsavedFile** unsaved_files,
    unsigned num_unsaved_files) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCursorForLocation(_In_ IDxcSourceLocation* location, _Outptr_result_nullonfailure_ IDxcCursor** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLocationForOffset(_In_ IDxcFile* file, unsigned offset, _Outptr_result_nullonfailure_ IDxcSourceLocation** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSkippedRanges(_In_ IDxcFile* file, _Out_ unsigned* pResultCount, _Outptr_result_buffer_(*pResultCount) IDxcSourceRange*** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDiagnosticDetails(unsigned index, DxcDiagnosticDisplayOptions options,
    _Out_ unsigned* errorCode,
    _Out_ unsigned* errorLine,
    _Out_ unsigned* errorColumn,
    _Out_ BSTR* errorFile,
    _Out_ unsigned* errorOffset,
    _Out_ unsigned* errorLength,
    _Out_ BSTR* errorMessage) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetInclusionList(_Out_ unsigned* pResultCount, _Outptr_result_buffer_(*pResultCount) IDxcInclusion*** pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE CodeCompleteAt(
      _In_ const char *fileName, unsigned line, unsigned column,
      _In_ IDxcUnsavedFile** pUnsavedFiles, unsigned numUnsavedFiles,
      _In_ DxcCodeCompleteFlags options,
      _Outptr_result_nullonfailure_ IDxcCodeCompleteResults **pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcType, "2ec912fd-b144-4a15-ad0d-1c5439c81e46")
struct IDxcType : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetSpelling(_Outptr_result_z_ LPSTR* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE IsEqualTo(_In_ IDxcType* other, _Out_ BOOL* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetKind(_Out_ DxcTypeKind* pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcUnsavedFile, "8ec00f98-07d0-4e60-9d7c-5a50b5b0017f")
struct IDxcUnsavedFile : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetFileName(_Outptr_result_z_ LPSTR* pFileName) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetContents(_Outptr_result_z_ LPSTR* pContents) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLength(_Out_ unsigned* pLength) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcCodeCompleteResults, "1E06466A-FD8B-45F3-A78F-8A3F76EBB552")
struct IDxcCodeCompleteResults : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetNumResults(_Out_ unsigned* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetResultAt(unsigned index, _Outptr_result_nullonfailure_ IDxcCompletionResult** pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcCompletionResult, "943C0588-22D0-4784-86FC-701F802AC2B6")
struct IDxcCompletionResult : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetCursorKind(_Out_ DxcCursorKind* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCompletionString(_Outptr_result_nullonfailure_ IDxcCompletionString** pResult) = 0;
};

CROSS_PLATFORM_UUIDOF(IDxcCompletionString, "06B51E0F-A605-4C69-A110-CD6E14B58EEC")
struct IDxcCompletionString : public IUnknown
{
  virtual HRESULT STDMETHODCALLTYPE GetNumCompletionChunks(_Out_ unsigned* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCompletionChunkKind(unsigned chunkNumber, _Out_ DxcCompletionChunkKind* pResult) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCompletionChunkText(unsigned chunkNumber, _Out_ LPSTR* pResult) = 0;
};

#ifdef _MSC_VER
#define CLSID_SCOPE __declspec(selectany) extern
#else
#define CLSID_SCOPE
#endif

CLSID_SCOPE const CLSID
    CLSID_DxcIntelliSense = {
                             0x3047833c,
                             0xd1c0,
                             0x4b8e,
                             {0x9d, 0x40, 0x10, 0x28, 0x78, 0x60, 0x59, 0x85}};

#endif