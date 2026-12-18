PROGRAM ARCEXT;

{$APPTYPE CONSOLE}
{$R ARCEXT.RES}

USES
  ztvMain,
  ztvBase,
  ztvGbls,
  Classes,
  Err_Msgs,
  SysUtils,
  ztvUnARC,
  ztvUnARJ,
  ztvUnBH,
  ztvUnCAB,
  ztvUUDecode,
  ztvUnGZIP,
  ztvUnLHA,
  ztvUnRAR,
  ztvUnTAR,
  ztvUnZIP,
  ztvUnZOO,
  ztvUnAce,
  Windows,
  ztvZipCheck,
  ztvZipTV;

TYPE
  TExtraction = ( ExtractArc, ListArc, TestArc );

TYPE
  TZipEventHandlers = CLASS( TObject )
    NumFilesSoFar     : INTEGER;
    ExtractionDone    : BOOLEAN;
    CurrentFileName   : STRING;
    ExtractionProcess : TExtraction;
    PROCEDURE ArcFileBegin     ( Sender : TObject ; FileName : STRING;
      RecNum : INTEGER ; VAR Extract : BOOLEAN );
    PROCEDURE ArcFileEnd       ( Sender : TObject ; FileName : STRING;
      CRC_PASS : BOOLEAN );
    PROCEDURE ArcFileError     ( Sender : TObject ; FileName : STRING;
      MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
    PROCEDURE ArcFileErrorX    ( Sender : TObject ; FileName : STRING;
      MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
    PROCEDURE ArcFileExists    ( Sender : TObject ; FileName : STRING;
      FileDate: TDateTime; VAR OverwriteMode : TOverwriteMode );
    PROCEDURE ArcFileNextVolume( Sender : TObject ; VAR VolumeName : STRING;
      VolumeID : STRING; FExists : BOOLEAN; VAR Cancel : BOOLEAN );
    PROCEDURE ArcFilePassword  ( Sender : TObject ; FileName : STRING;
      VAR Password : STRING ; VAR TryAgain : BOOLEAN );
    PROCEDURE ArcFileRename    ( Sender : TObject ; VAR FileName : STRING );
    PROCEDURE ArcFileTotals    ( Sender : TObject ; NumFiles : INTEGER );
    PROCEDURE ArcFileView      ( Sender : TObject ; Offset , FileNum  : INTEGER );
  END;

TYPE
  TCheckEventHandlers = CLASS( TOBJECT )
    NumFilesSoFar     : INTEGER;
    CurrentFileName   : STRING;
    ExtractionProcess : TExtraction;
    PROCEDURE CheckFileBegin     ( Sender : TObject ; FileName : STRING ;
      RecNum : INTEGER ; VAR Extract : BOOLEAN );
    PROCEDURE CheckFileError     ( Sender : TObject ; FileName : STRING;
      MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
    PROCEDURE CheckFileNextVolume( Sender : TObject ; VAR VolumeName : STRING;
      VolumeID : STRING; FExists : BOOLEAN; VAR Cancel : BOOLEAN );
    PROCEDURE CheckFilePassword  ( Sender : TObject ; FileName : STRING;
      VAR Password : STRING ; VAR TryAgain : BOOLEAN );
    PROCEDURE CheckFileStatus    ( Sender : TObject ; FileName : STRING; PassFail : BOOLEAN );
  END;

VAR
  ArcFile          : TZipTV;
  ExtractProcess   : TExtraction;
  CreateDirs       : BOOLEAN;
  Overwrite        : BOOLEAN;
  OverwriteNewer   : BOOLEAN;
  RenameExisting   : BOOLEAN;
  FreshenFiles     : BOOLEAN;
  TestFiles        : BOOLEAN;
  ArcFileSpec      : STRING;
  ExtractTo        : STRING;
  ExtractFileSpecs : TStringList;

CONST
  DosDelimSet : SET OF CHAR = [ '\' , ':' , #0 ];
  ARCEXTVersion = '1.0b';
  ARCEXTDate = 'Dec 10 1999';

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION Down( S : STRING ): STRING;
BEGIN
  DOWN := AnsiLowerCase (S);
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION Dupl( Ch : CHAR ; N : INTEGER ) : STRING;
VAR
 I : INTEGER;
 S : STRING;
BEGIN
  S := '';
  FOR I := 1 TO N DO
    S := S + Ch;
  Dupl := S;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION RPad( S : STRING ; Width : INTEGER ) : STRING;
BEGIN
  IF ( LENGTH( S ) > Width ) THEN
    System.DELETE( S, SUCC( WIDTH ), 32767 )
  ELSE
    S := S + DUPL( ' ' , Width - System.LENGTH( S ) );
  RPad := S;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION AddBackSlash( CONST DirName : STRING ) : STRING;
BEGIN
  IF ((DirName = '') OR (DirName[System.LENGTH(DirName)] IN DosDelimSet)) THEN
    AddBackSlash := DirName
  ELSE
    AddBackSlash := DirName + '\';
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION SArcType( ArcType : TArcType ) : STRING;
BEGIN
  TRY
    SArcType := ArcTypeNames[ ArcType ];
  EXCEPT
    SArcType := '          ';
  END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION GetExtractedFileName( FileName : STRING ) : STRING;
BEGIN
  Result := FileName;
  IF ( System.LENGTH( ExtractTo ) > 0 ) THEN
    System.DELETE( Result, 1, System.LENGTH( ExtractTo ) );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE DisplayArcFileName( ArcFileName : STRING );
BEGIN
  IF ( System.LENGTH( ArcFileName ) > 12 ) THEN BEGIN
    WRITELN( ArcFileName );
    WRITE  ( '            ' );
  END ELSE
    WRITE( RPad( ArcFileName , 12 ) );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE SayExtracting( EProcess : TExtraction ; CONST FileName : STRING );
BEGIN
  CASE EProcess OF
    TestArc : WRITE( '  testing: '   , FileName, '  ' );
    ELSE
      WRITE( '  extracting: ', FileName, '  ' );
  END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE DisplayContentsHeader( ArcFileName : STRING ; ChkSum : BOOLEAN );
VAR
  AType: string;
BEGIN
  WRITELN;
  AType:=SArctype(ArcFile.ArcType);
  IF Length(AType)>0 THEN
    WHILE atype[length(atype)]=' ' DO Delete(AType,Length(AType),1);
  WRITE( 'Archive --> ', ArcFileName, '  [',AType,']');
  WRITELN;
  WRITELN;
  WRITE  ( 'Name            Length   Method   Ratio      Size      Date & Time     ' );
  IF ChkSum THEN
    WRITELN( 'ChkSum' )
  ELSE
    WRITELN( 'CRC-32' );
  WRITELN( '------------  --------  --------  -----  --------  ------------------ --------' );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileView( Sender : TObject ; Offset , FileNum : INTEGER );
BEGIN
  IF ( NOT ( ArcFile.IsArcValid( ArcFile.ArcType ) ) ) THEN
    EXIT;
  IF ( FileNum = 1 ) THEN
    DisplayContentsHeader( ArcFile.ArchiveFile , FALSE );
  DisplayArcFileName( ArcFile.FileName );
  WITH ArcFile DO BEGIN
    WRITE  ( UnpackedSize : 10 );
    WRITE  ( sCompressionMethod : 10, ' ' );
    WRITE  ( Ratio : 4 , '%' );
    WRITE  ( PackedSize : 11 );
    WRITE  ( '  ', FormatDateTime( 'dd mmm yy' , Date ) );
    WRITE  ( ' ', FormatDateTime( 'hh:mm:ss' , Date ) );
    WRITELN( ' ', Down( IntToHex( CRC , 8 ) ));
  END;
  INC( NumFilesSoFar );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileTotals( Sender : TObject ; NumFiles : INTEGER );
VAR
  ArcFileDate : TDateTime;
BEGIN
  IF ( NumFiles = 0 ) THEN EXIT;
  WRITELN( '------------  --------  --------  -----  --------  ------------------ --------' );
  WRITE( '*Totals' , NumFiles : 5 );
  WITH ArcFile DO BEGIN
    WRITE  ( TotalUnpackedSize : 10 );
    WRITE  ( '            ' );
    WRITE  ( TotalRatio : 3, '%' );
    WRITE  ( TotalPackedSize : 11 );
    ArcFileDate := FileDateToDateTime( FileAge( ArchiveFile ) );
    WRITE  ( '  ', FormatDateTime( 'dd mmm yy' , ArcFileDate ) );
    WRITELN( ' ', FormatDateTime( 'hh:mm:ss'  , ArcFileDate ) );
  END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileError( Sender : TObject; FileName : STRING; MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
BEGIN
  IF ( NumFilesSoFar > 0 ) THEN
    IF ( ECode = V_VOLNEXT ) THEN BEGIN
      WRITELN;
      WRITE( 'Insert disk with archive volume ', VolumeID, '.  Press enter to continue.' );
      READLN;
      SayExtracting( ExtractionProcess , GetExtractedFileName( CurrentFileName ) );
    END ELSE
      IF ( ECode < 25999 ) THEN BEGIN
        WRITELN;
        WRITELN( '   *** Error: ', LoadStr( Ecode ), '   ', MsgEX );
      END ELSE BEGIN
        WRITELN;
        WRITELN( '   *** Message: ', LoadStr( Ecode ), '   ', MsgEX );
      END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileErrorX( Sender : TObject; FileName : STRING; MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
BEGIN
  IF ( NumFilesSoFar > 0 ) THEN
    IF ( ECode = V_VOLNEXT ) THEN BEGIN
      WRITELN;
      WRITE( 'Insert disk with archive volume ', VolumeID, '.  Press enter to continue.' );
      READLN;
      SayExtracting( ExtractionProcess , GetExtractedFileName( CurrentFileName ) );
    END ELSE
      IF ( ECode < 25999 ) THEN BEGIN
        WRITELN;
        WRITELN( '   *** Error: ', LoadStr( Ecode ), '   ', MsgEX );
      END ELSE BEGIN
        WRITELN;
        WRITELN( '   *** Message: ', LoadStr( Ecode ), '   ', MsgEX );
      END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileNextVolume(     Sender     : TObject;
                                               VAR VolumeName : STRING;
                                                   VolumeID   : STRING;
                                                   FExists    : BOOLEAN;
                                               VAR Cancel     : BOOLEAN );
BEGIN
  IF ( NOT FExists ) THEN BEGIN
    WRITELN;
    WRITE( 'Insert disk with archive volume ', VolumeID, '.  Press ENTER to continue.' );
    READLN;
    SayExtracting( ExtractionProcess , GetExtractedFileName( CurrentFileName ) );
  END;
  Cancel := FALSE;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileBegin( Sender : TObject ; FileName : STRING; RecNum : INTEGER ; VAR Extract : BOOLEAN );
BEGIN
  INC( NumFilesSoFar );
  ExtractionDone := FALSE;
  IF FreshenFiles THEN
    IF ( NOT FileExists( FileName ) ) THEN BEGIN
      Extract := FALSE;
      EXIT;
    END;
  SayExtracting( ExtractionProcess , GetExtractedFileName( FileName ) );
  CurrentFileName := FileName;
  ExtractionDone  := TRUE;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileRename( Sender : TObject ; VAR FileName : STRING );
VAR
  NewFileName : STRING;
  Path        : STRING;
  Name        : STRING;
  Ext         : STRING;
  Index       : INTEGER;
BEGIN
  IF FileExists( FileName ) THEN BEGIN
    Index := 0;
    Path  := ExtractFilePath( FileName );
    Name  := ExtractFileName( FileName );
    Ext   := ExtractFileExt ( FileName );
    IF ( Ext <> '' ) THEN
      Name  := COPY( Name, 1, System.LENGTH( Name ) - System.LENGTH( Ext ) );
    REPEAT
      INC( Index );
      NewFileName := Path + Name + '-' + IntToStr( Index ) + Ext;
    UNTIL ( NOT FileExists( NewFileName ) );
    FileName := NewFileName;
  END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileEnd( Sender : TObject ; FileName : STRING; CRC_PASS : BOOLEAN );
BEGIN
  IF ExtractionDone THEN
    IF ( NOT CRC_PASS ) THEN
      WRITELN( ' --> CRC ERROR!' )
    ELSE
      WRITELN( CHR( 8 ), CHR( 8 ), CHR( 8 ), CHR( 8 ), ' --> Done.' );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFilePassword( Sender : TObject ; FileName : STRING; VAR Password : STRING ; VAR TryAgain : BOOLEAN );
BEGIN
  WRITE( 'Enter password for ', GetExtractedFileName( FileName ), ': ' );
  READLN( Password );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileExists(     Sender        : TObject;
                                               FileName      : STRING;
                                               FileDate      : TDateTime;
                                           VAR OverwriteMode : TOverwriteMode );
VAR
  YesNo  : CHAR;
  Accept : BOOLEAN;
BEGIN
  IF OverwriteNewer THEN
    Accept := ( FileDateToDateTime( FileAge( FileName ) ) < FileDate )
  ELSE
    Accept := TRUE;
  IF ( Accept AND ( NOT Overwrite ) AND ( NOT RenameExisting ) ) THEN BEGIN
     WRITE( 'Overwrite ', GetExtractedFileName( FileName ), ' (y/n/a/q)? ' );
     READLN( YesNo );
     CASE UpCase( YesNo ) OF
       'N'  : OverwriteMode := omSkip;
       'Q'  : BEGIN Halt; END;
       'A'  : BEGIN
         OverwriteMode := omOverwrite;
         TZipCommon( Sender ).ConfirmOverwrites := FALSE;
       END;
       ELSE
         BEGIN
           OverwriteMode := omOverwrite;
           TZipCommon( Sender ).ConfirmOverwrites := TRUE;
         END;
     END;
  END;
  ExtractionDone := FALSE;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TCheckEventHandlers.CheckFileError( Sender : TObject; FileName : STRING; MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
BEGIN
  IF ( NumFilesSoFar > 0 ) THEN
    IF ( ECode = V_VOLNEXT ) THEN BEGIN
      WRITELN;
      WRITE( 'Insert disk with archive volume ', VolumeID, '.  Press ENTER to continue.' );
      READLN;
      SayExtracting( ExtractionProcess , CurrentFileName );
    END
  ELSE
    IF ( ECode < 25999 ) THEN BEGIN
      WRITELN;
      WRITELN( '   *** Error: ', LoadStr( Ecode ), '   ', MsgEX );
    END
  ELSE
    BEGIN
      WRITELN;
      WRITELN( '   *** Message: ', LoadStr( Ecode ), '   ', MsgEX );
    END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TCheckEventHandlers.CheckFileBegin( Sender : TObject ; FileName : STRING ; RecNum : INTEGER ; VAR Extract : BOOLEAN );
BEGIN
   INC( NumFilesSoFar );
   SayExtracting( ExtractionProcess , FileName );
   CurrentFileName := FileName;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TCheckEventHandlers.CheckFileStatus( Sender : TObject ; FileName : STRING; PassFail : BOOLEAN );
BEGIN
  IF ( NOT PassFail ) THEN
    WRITELN( '--> CRC ERROR!' )
  ELSE
    WRITELN( '--> OK' );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TCheckEventHandlers.CheckFilePassword( Sender : TObject ; FileName : STRING; VAR Password : STRING ; VAR TryAgain : BOOLEAN );
BEGIN
  WRITE( 'Enter password for ', FileName, ': ' );
  READLN( Password );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TCheckEventHandlers.CheckFileNextVolume(     Sender     : TObject;
                                                   VAR VolumeName : STRING;
                                                       VolumeID   : STRING;
                                                       FExists    : BOOLEAN;
                                                   VAR Cancel     : BOOLEAN );
BEGIN
   Cancel := FALSE;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE DisplayContents( FileName : STRING );
VAR
  ZipEventHandlers : TZipEventHandlers;
  ISpec            : INTEGER;
BEGIN
  TRY
    ArcFile              := TZipTV.Create( NIL );
    ArcFile.ArchiveFile  := FileName;
    IF ArcFile.IsArcValid( ArcFile.ArcType ) THEN BEGIN
      ZipEventHandlers     := TZipEventHandlers.Create;
      ArcFile.OnRead       := ZipEventHandlers.ArcFileView;
      ArcFile.OnTotals     := ZipEventHandlers.ArcFileTotals;
      ArcFile.OnError      := ZipEventHandlers.ArcFileError;
      ArcFile.OnNextVolume := ZipEventHandlers.ArcFileNextVolume;
      ZipEventHandlers.NumFilesSoFar := 0;
      ArcFile.FileSpec.Clear;
      IF ( ExtractFileSpecs.Count > 0 ) THEN
        FOR ISpec := 0 TO PRED( ExtractFileSpecs.Count ) DO
          ArcFile.FileSpec.Add( ExtractFileSpecs[ ISpec ] )
      ELSE
        Arcfile.FileSpec.Add( '*.*' );
      ArcFile.Activate;
      ZipEventHandlers.Free;
    END;
    ArcFile.Free;
   EXCEPT
   END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE ExtractContents( FileName : STRING );
VAR
  ExtractComponent: TUnBase;
  ZipEventHandlers: TZipEventHandlers;
  ISpec: INTEGER;
BEGIN
  TRY
    ArcFile := TZipTV.Create( NIL );
    ArcFile.ArchiveFile := FileName;
    IF ArcFile.IsArcDecompressable( ArcFile.ArcType ) THEN BEGIN
      ArcFile.FileSpec.Clear;
      ArcFile.FileSpec.Add( '*.*' );
      ArcFile.Activate;
      CASE ArcFile.ArcType OF
        atAce       : ExtractComponent := TUnACE.Create ( NIL );
        atArc,
        atArcExe    : ExtractComponent := TUnARC.Create( NIL );
        atArj,
        atArjExe    : ExtractComponent := TUnARJ.Create( NIL );
        atBH,
        atBHExe     : ExtractComponent := TUnBH.Create( NIL );
        atCAB       : BEGIN
          IF IsUNCABDLLAvailable THEN
            ExtractComponent := TUnCAB.Create( NIL )
          ELSE
            BEGIN
              WRITELN( 'Archive: ', FileName );
              WRITELN( '   *** Error: CAB file extraction not supported because CABINET.DLL not found.' );
              ExtractComponent := NIL;
            END;
        END;
        atGZIP      : ExtractComponent := TUnGZIP.Create( NIL );
        atLHA,
        atLhaExe,
        atLZH,
        atLzhExe    : ExtractComponent := TUnLHA.Create( NIL );
        atRar,
        atRarExe    : BEGIN
          IF IsUNRARDLLAvailable THEN
            ExtractComponent := TUnRAR.Create( NIL )
          ELSE
            BEGIN
              WRITELN( 'Archive: ', FileName );
              WRITELN( '   *** Error: RAR file extraction not supported because UNRAR.DLL not found.' );
              ExtractComponent := NIL;
            END;
        END;
        atTar       : ExtractComponent := TUnTAR.Create( NIL );
        atUUE       : ExtractComponent := TUUDecode.Create( NIL );
        atZip,
        atZipExe    : BEGIN
          ExtractComponent := TUnZIP.Create( NIL );
          ExtractComponent.ZipCmntBufSize := ArcFile.ZipCmntBufSize;
        END;
        atZoo       : ExtractComponent := TUnZOO.Create( NIL );
        ELSE
          BEGIN
            ExtractComponent := NIL;
            WRITELN( 'Archive: ' , FileName );
            WRITELN( '   *** Error: Extraction not supported for this type of file.' );
          END;
      END;
      IF ASSIGNED( ExtractComponent ) THEN BEGIN
        ZipEventHandlers                := TZipEventHandlers.Create;
        ZipEventHandlers.ExtractionProcess := ExtractProcess;
        ZipEventHandlers.NumFilesSoFar     := 0;
        ExtractComponent.OnBegin        := ZipEventHandlers.ArcFileBegin;
        ExtractComponent.OnEnd          := ZipEventHandlers.ArcFileEnd;
        ExtractComponent.OnFileExists   := ZipEventHandlers.ArcFileExists;
        ExtractComponent.OnGetPassword  := ZipEventHandlers.ArcFilePassword;
        ExtractComponent.OnError        := ZipEventHandlers.ArcFileErrorX;
        ExtractComponent.OnNextVolume   := ZipEventHandlers.ArcFileNextVolume;
        IF RenameExisting THEN
          TUnZip( ExtractComponent ).OnRenameCompressedFile := ZipEventHandlers.ArcFileRename;
        ExtractComponent.ExtractDir     := ExtractTo;
        ExtractComponent.ArchiveFile    := ArcFile.ArchiveFile;
        ExtractComponent.UseStoredDirs  := CreateDirs;
        WRITELN;
        WRITELN( 'Archive: ', ExtractComponent.ArchiveFile );
        ArcFile.FileSpec.Clear;
        IF ( ExtractFileSpecs.Count > 0 ) THEN
          FOR ISpec := 0 TO PRED( ExtractFileSpecs.Count ) DO
             ExtractComponent.FileSpec.Add( ExtractFileSpecs[ ISpec ] )
        ELSE
          ExtractComponent.FileSpec.Add( '*.*' );
        ExtractComponent.Extract;
        ZipEventHandlers.Free;
      END;
      IF ASSIGNED( ExtractComponent ) THEN
        ExtractComponent.Free;
    END;
    IF ASSIGNED( ArcFile ) THEN
      ArcFile.Free;
   EXCEPT
   END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE VerifyContents( FileName : STRING );
VAR
  TestComponent      : TZipCheck;
  CheckEventHandlers : TCheckEventHandlers;
  ISpec              : INTEGER;
  atype              : string;
BEGIN
  TRY
    TestComponent := TZipCheck.Create( NIL );
    TestComponent.ArchiveFile := FileName;
    IF TestComponent.IsArcVerifyable( TestComponent.ArcType ) THEN BEGIN
      CheckEventHandlers := TCheckEventHandlers.Create;
      CheckEventHandlers.NumFilesSoFar     := 0;
      CheckEventHandlers.ExtractionProcess := ExtractProcess;
      TestComponent.OnBegin        := CheckEventHandlers.CheckFileBegin;
      TestComponent.OnStatus       := CheckEventHandlers.CheckFileStatus;
      TestComponent.OnGetPassword  := CheckEventHandlers.CheckFilePassword;
      TestComponent.OnError        := CheckEventHandlers.CheckFileError;
      TestComponent.OnNextVolume   := CheckEventhandlers.CheckFileNextVolume;
      WRITELN;
      atype:=SArctype(testcomponent.arctype);
      if length(atype)>0 then
      while atype[length(atype)]=' ' do delete(atype,length(atype),1);
      WRITELN( 'Archive --> ', filename, '  [',atype,']');
      WRITELN;
      TestComponent.FileSpec.Clear;
      IF ( ExtractFileSpecs.Count > 0 ) THEN
        FOR ISpec := 0 TO PRED( ExtractFileSpecs.Count ) DO
          TestComponent.FileSpec.Add( ExtractFileSpecs[ ISpec ] )
      ELSE
        TestComponent.FileSpec.Add( '*.*' );
      TestComponent.Activate;
      CheckEventHandlers.Free;
    END;
    IF ASSIGNED( TestComponent ) THEN
      TestComponent.Free;
  EXCEPT
  END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE ProcessFileSpec( FileSpec : STRING );
VAR
  SearchRec: TSearchRec;
  Path: STRING;
  Result: INTEGER;
BEGIN
  FileSpec := ExpandFileName( FileSpec );
  Path     := ExtractFilePath( FileSpec );
  IF ( ExtractFileExt( FileSpec ) = '' ) THEN
    FileSpec := FileSpec + '.*';
  Result := FindFirst( FileSpec, faAnyFile, SearchRec );
  WHILE ( Result = 0 ) DO BEGIN
    IF ( ( SearchRec.Attr AND ( faDirectory OR faVolumeID ) ) = 0 ) THEN
      CASE ExtractProcess OF
         ExtractArc : ExtractContents( Path + SearchRec.Name );
         ListArc    : DisplayContents( Path + SearchRec.Name );
         TestArc    : VerifyContents ( Path + SearchRec.Name );
      END;
    Result := FindNext( SearchRec );
  END;
  SysUtils.FindClose( SearchRec );
  ExtractFileSpecs.Free;
END;


// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE DisplayHelp;
BEGIN
  WRITELN;
  WRITELN('Example ARCEXT commands:');
  WRITELN('------------------------');
  WRITELN;
  WRITELN('   arcext docs.zip                 -- extract all files from docs.zip' );
  WRITELN('                                      to current directory' );
  WRITELN('   arcext -v docs.zip              -- list all files in docs.zip' );
  WRITELN('   arcext -t docs.zip              -- test files in docs.zip' );
  WRITELN('   arcext -p c:\mydocs docs.zip    -- extract all files from docs.zip' );
  WRITELN('                                      to c:\mydocs');
  WRITELN('   arcext -u -o docs.zip           -- extract only newer files from docs.zip' );
  WRITELN('                                      and overwrite existing files without' );
  WRITELN('                                      asking.' );
  WRITELN;
  WRITE('Press ENTER to continue: ' );Readln;
  WRITELN;
  WRITELN('Usage:');
  WRITELN('------');
  WRITELN;
  WRITELN('  ARCEXT {-commands -commands ...} {d:}{\path\}filespec{.ext} {files ...}' );
  WRITELN;
  WRITELN('Commands:' );
  WRITELN('---------');
  WRITELN;
  WRITELN('   e : extract files from archive (default)' );
  WRITELN('   v : list contents of archive' );
  WRITELN('   t : test achive integrity' );
  WRITELN;
  WRITELN('   o : overwrite existing files without prompting');
  WRITELN('   f : freshen -- extract newer version of existing files only' );
  WRITELN('   n : update  -- extract only newer files or nonexisting files' );
  WRITELN('   r : rename  -- automatically rename files if they already exist' );
  WRITELN;
  WRITELN('   d : restore/create directory structure stored in archive');
  WRITELN('   p outputpath : Extract files to outputpath.  Default is current directory.' );
  WRITELN;
END;


// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION GetParameters : BOOLEAN;
VAR
  IParam: INTEGER;
  NParams: INTEGER;
  SParam: STRING;

  PROCEDURE BadOption;
  BEGIN
    WRITELN( SParam , ' is an invalid option.' );
  END;

BEGIN
  GetParameters    := FALSE;
  ExtractProcess   := ExtractArc;
  ExtractTo        := AddBackSlash( GetCurrentDir );
  Overwrite        := FALSE;
  OverwriteNewer   := FALSE;
  CreateDirs       := FALSE;
  FreshenFiles     := FALSE;
  TestFiles        := FALSE;
  RenameExisting   := FALSE;
  ArcFileSpec      := '';
  ExtractFileSpecs := TStringList.Create;

  NParams := ParamCount;

  IF ( NParams > 0 ) THEN BEGIN
    IParam := 1;
    WHILE ( IParam <= NParams ) DO BEGIN
      SParam := ParamStr( IParam );
      IF ( ( SParam[ 1 ] = '/' ) OR ( SParam[ 1 ] = '-' ) ) THEN
        IF ( LENGTH( SParam ) <> 2 ) THEN BEGIN
          BadOption;
          EXIT;
        END
        ELSE
          CASE UpCase( SParam[ 2 ] ) OF
            'F' : FreshenFiles   := TRUE;
            'D' : CreateDirs     := TRUE;
            'U' : OverwriteNewer := TRUE;
            'O' : Overwrite      := TRUE;
            'P' : BEGIN
              INC( IParam );
              ExtractTo := AddBackSlash( ParamStr( IParam ) );
            END;
            'R' : RenameExisting := TRUE;
            'T' : ExtractProcess := TestArc;
            'V' : ExtractProcess := ListArc;
            'E' : ExtractProcess := ExtractArc;
            ELSE
              BEGIN
                BadOption;
                EXIT;
              END;
          END
        ELSE
          IF ( ArcFileSpec = '' ) THEN
            ArcFileSpec := SParam
          ELSE
            ExtractFileSpecs.Add( SParam );
        INC( IParam );
    END;
    IF ( ExtractFileSpecs.Count = 0 ) THEN
      ExtractFileSpecs.Add( '*.*' );
    GetParameters := ( ArcFileSpec <> '' );
  END;
END;

BEGIN
  WRITELN('ARChiverEXTractor '+arcextversion+'   Copyright(c) 1998,1999 by Ivan Petrovic   '+ARCEXTDate );
  WRITELN('Archive extraction -- ZIP,CAB,LHA,ARJ,RAR,ARC,ACE,GZIP,TAR,UUE,XXE,ZOO,BH');
  WRITELN('  Internet: http://ipsoft.cjb.net   E-mail: arcext@ipsoft.cjb.net');
  WRITELN('  Using ZipTV components: http://www.ziptv.com');

  IF GetParameters THEN
    ProcessFileSpec( ArcFileSpec )
  ELSE
    DisplayHelp;
END.
