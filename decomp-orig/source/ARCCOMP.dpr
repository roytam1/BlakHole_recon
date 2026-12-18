PROGRAM ARCCOMP;

{$APPTYPE CONSOLE}
{$R ARCCOMP.RES}

USES
  ztvMain,
  ztvBase,
  ztvGbls,
  Classes,
  Err_Msgs,
  SysUtils,
  ztvBlakHole,
  ztvMakeCAB,
  ztvUUDecode,
  ztvLHA,
  ztvZipIt,
  Windows,
  ztvZipTV;

TYPE
  TCompression = ( AddFiles, MoveFiles );

TYPE
  TZipEventHandlers =
    CLASS( TObject )
      NumFilesSoFar      : INTEGER;
      CompressionDone    : BOOLEAN;
      CurrentFileName    : STRING;
      CompressionProcess : TCompression;
      PROCEDURE ArcFileBegin     ( Sender : TObject ; FileName : STRING;
        RecNum : INTEGER ; VAR Compress : BOOLEAN );
      PROCEDURE ArcFileEnd       ( Sender : TObject ; FileName : STRING;
        CRC_PASS : BOOLEAN );
      PROCEDURE ArcFileErrorX    ( Sender : TObject ; FileName : STRING;
        MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
      PROCEDURE ArcReplaceFile   (Sender: TObject; OldFN, FN: String; OldDate,
        NewDate: TDateTime; OldFileSize, NewFileSize, OldAttr, NewAttr: Integer;
        var Replace: Boolean);
    END;

VAR
  ArcFile             : TZipTV;
  CompressProcess     : TCompression;
  RecursiveSubFolders : BOOLEAN;
  StorePathnames      : BYTE;
  ArcDate             : BYTE;
  Update              : BOOLEAN;
  Password            : STRING;
  CompressionType     : BYTE;
  ArcFileSpec         : STRING;
  AddFileSpecs        : TStringList;
  Ext                 : String[4];

CONST
   ARCCOMPVersion = '1.0b';
   ARCCOMPDate = 'Dec 10 1999';

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
FUNCTION Down( S : STRING ): STRING;
BEGIN
  DOWN := AnsiLowerCase (S);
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
PROCEDURE SayCompressing( EProcess : TCompression ; CONST FileName : STRING );
BEGIN
  CASE EProcess OF
    AddFiles    : WRITE( '  adding: '   , FileName, '  ' );
    MoveFiles   : WRITE( '  moving: '   , FileName, '  ' );
  END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileErrorX( Sender : TObject; FileName : STRING; MsgEX : STRING; VolumeID : STRING; ECode : INTEGER );
BEGIN
  IF ( NumFilesSoFar > 0 ) THEN
    IF ( ECode = V_VOLNEXT ) THEN BEGIN
      WRITELN;
      WRITE( 'Insert disk with archive volume ', VolumeID, '.  Press <ENTER> to continue.' );
      READLN;
      SayCompressing( CompressionProcess , CurrentFileName );
    END ELSE
      IF ( ECode < 25999 ) THEN BEGIN
        WRITELN;
        WRITELN( 'ERROR: ', LoadStr( Ecode ), '   ', MsgEX );
      END ELSE BEGIN
        WRITELN;
        WRITELN( 'MESSAGE: ', LoadStr( Ecode ), '   ', MsgEX );
      END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileBegin( Sender : TObject ; FileName : STRING;
RecNum : INTEGER ; VAR Compress : BOOLEAN );
BEGIN
  INC( NumFilesSoFar );
  CompressionDone := FALSE;
  SayCompressing( CompressionProcess , FileName );
  CurrentFileName := FileName;
  CompressionDone := TRUE;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcFileEnd( Sender : TObject ; FileName : STRING;
CRC_PASS : BOOLEAN );
BEGIN
  IF CompressionDone THEN
    IF ( NOT CRC_PASS ) THEN
      WRITELN( ' --> CRC ERROR!' )
    ELSE
      WRITELN( ' --> Done.' );
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE TZipEventHandlers.ArcReplaceFile   (Sender: TObject; OldFN, FN: String; OldDate, NewDate: TDateTime; OldFileSize, NewFileSize, OldAttr, NewAttr: Integer; var Replace: Boolean);
VAR
  YesNo  : CHAR;
  Accept : BOOLEAN;
BEGIN
 Writeln(Datetimetostr(NewDate),' : ',Datetimetostr(OldDate));
 IF NOT Update THEN Accept := True
   ELSE BEGIN
     Accept := NewDate > OldDate;
   END;
 CompressionDone := FALSE;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE ProcessContents( FileName : STRING );
VAR
  CompressComponent: TCompBase;
  ZipEventHandlers: TZipEventHandlers;
  ISpec: INTEGER;
  Temps: STRING;
BEGIN
  TRY
    ArcFile := TZipTV.Create( NIL );
    ArcFile.ArchiveFile := FileName;
    CompressComponent := NIL;
    IF NOT FileExists ( FileName) THEN BEGIN
      Temps := Down(ExtractFileExt(FileName));
      IF (Temps = '.bh') THEN
        CompressComponent := TBlakHole.Create( NIL );
      IF (Temps = '.cab') THEN
        CompressComponent := TMakeCAB.Create( NIL );
      IF (Temps = '.lha') OR (Temps = '.lzh') THEN
        CompressComponent := TLHA.Create( NIL );
      IF (Temps = '.zip') THEN
        CompressComponent := TZIP.Create( NIL );
      if temps='.lzh' then temps:='.lha';
      ext:=temps;
    END ELSE BEGIN
      CASE ArcFile.ArcType OF
        atBh, atBhExe   : BEGIN CompressComponent := TBlakHole.Create( NIL ); ext:='.bh'; END;
        atCab           : BEGIN CompressComponent := TMakeCAB.Create( NIL ); ext:='.cab'; END;
        atLha, atLhaExe,
        atLzh, atLzhExe : BEGIN CompressComponent := TLHA.Create( NIL ); ext:='.lha'; END;
        atZip, atZipExe : BEGIN CompressComponent := TZIP.Create( NIL ); ext:='.zip'; END;
      END;
    END;
    IF NOT ASSIGNED( CompressComponent ) THEN BEGIN
      WRITELN( 'Archive: ' , FileName );
      WRITELN( '   ERROR: Compression not supported for this type of file.' );
    END;
    IF ASSIGNED( CompressComponent ) THEN BEGIN
      ZipEventHandlers                    := TZipEventHandlers.Create;
      ZipEventHandlers.CompressionProcess := CompressProcess;
      ZipEventHandlers.NumFilesSoFar      := 0;

      CompressComponent.OnBegin         := ZipEventHandlers.ArcFileBegin;
      CompressComponent.OnEnd          := ZipEventHandlers.ArcFileEnd;
      CompressComponent.OnReplaceFile  := ZipEventHandlers.ArcReplaceFile;
      CompressComponent.OnError        := ZipEventHandlers.ArcFileErrorX;

      CompressComponent.ArchiveFile := ArcFile.ArchiveFile;
      CompressComponent.RecurseDirs := RecursiveSubFolders;
      CASE StorePathNames OF
        0 : CompressComponent.StoredDirNames := sdNone;
        1 : CompressComponent.StoredDirNames := sdRelative;
        2 : CompressComponent.StoredDirNames := sdAbsoluteNoDrv;
      END;
      CASE CompressProcess OF
        AddFiles    : CompressComponent.Switch:=swAdd;
        MoveFiles   : CompressComponent.Switch:=swMove;
      END;
      CASE ArcDate OF
        0 : CompressComponent.DateAttribute := daFileDate;
        1 : CompressComponent.DateAttribute := daSysDate;
      END;

      IF ( Password <> '') THEN BEGIN
        IF (Ext='.bh') OR (Ext='.zip') THEN
          CompressComponent.Password := Password
        ELSE BEGIN
          Writeln('ERROR: Password protection not supported for that file format.');
          Readln;
        END;
      END;

      IF (Ext = '.bh') THEN
        CASE CompressionType OF
          0: BEGIN CompressComponent.CompressMethod := cmStore; END;
          1: BEGIN
            CompressComponent.CompressMethod := cmDeflate;
            CompressComponent.DeflateType := TDeflateType( 1 );
          END;
          2: BEGIN
            CompressComponent.CompressMethod := cmDeflate;
            CompressComponent.DeflateType := TDeflateType( 3 );
          END;
      END;
      IF (Ext = '.cab') THEN
        CASE CompressionType OF
          0: CompressComponent.CompressMethod := cmStore;
          1: CompressComponent.CompressMethod := cmMsZip;
          2: CompressComponent.CompressMethod := cmLzx;
        END;
      IF (Ext = '.lha') THEN
        CASE CompressionType OF
          0: CompressComponent.CompressMethod := cmStore;
          1: CompressComponent.CompressMethod := cmFrozen1;
          2: CompressComponent.CompressMethod := cmFrozen5;
        END;
      IF (Ext = '.zip') THEN
        CASE CompressionType OF
          0: CompressComponent.CompressMethod := cmStore;
          1: BEGIN
            CompressComponent.CompressMethod := cmDeflate;
            CompressComponent.DeflateType := TDeflateType( 1 );
          END;
          2: BEGIN
            CompressComponent.CompressMethod := cmDeflate;
            CompressComponent.DeflateType := TDeflateType( 3 );
          END;
        END;

      WRITELN( 'Archive: ', CompressComponent.ArchiveFile );
      ArcFile.FileSpec.Clear;
      IF ( AddFileSpecs.Count > 0 ) THEN
        FOR ISpec := 0 TO PRED( AddFileSpecs.Count ) DO
           CompressComponent.FileSpec.Add( AddFileSpecs[ ISpec ] )
      ELSE
        CompressComponent.FileSpec.Add( '*.*' );
      CompressComponent.Compress;
      IF (ZipEventHandlers.NumFilesSoFar = 0) THEN
        WRITELN('WARNING: Nothing to add or update...');
      ZipEventHandlers.Free;
    END;
    IF ASSIGNED( CompressComponent ) THEN
      CompressComponent.Free;
    IF ASSIGNED( ArcFile ) THEN
      ArcFile.Free;
   EXCEPT
   END;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE ProcessFileSpec( FileSpec : STRING );
BEGIN
  ProcessContents( FileSpec );
  AddFileSpecs.Free;
END;

// -=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=--=-
PROCEDURE DisplayHelp;
BEGIN
  WRITELN('Example ARCCOMP commands:');
  WRITELN('-------------------------');
  WRITELN;
  WRITELN('   arccomp -a -r docs.zip "c:\my documents\*.doc"     ');
  WRITELN('       Compress all *.doc files from  "c:\my documents" directory to archive');
  WRITELN('       docs.zip' );
  WRITELN;
  WRITELN('   arccomp -a -ssecret -c0 -r -p stuff.cab "c:\my stuff\*.*"     ');
  WRITELN('       Compress all files from "c:\my stuff" directory and subdirectories to');
  WRITELN('       archive stuff.cab with no compression and with password "secret"');
  WRITELN;

  WRITE('Press ENTER to continue: ' );Readln;
  WRITELN;
  WRITELN('Usage:');
  WRITELN('------');
  WRITELN;
  WRITELN('  ARCCOMP {-commands -commands ...} {d:}{\path\}filespec.ext {files ...}' );
  WRITELN;
  WRITELN('Commands:' );
  WRITELN('---------');
  WRITELN;
  WRITELN('   a           : add files to archive (default)' );
  WRITELN('   u           : update files to archive' );
  WRITELN('   m           : move files to archive [files only]' );
  WRITELN;
  WRITELN('   r           : recurse subdirectories');
  WRITELN('   p|P         : store relative Pathnames|store full Pathnames' );
  WRITELN('   c<0..2>     : set compression level (0 - store; 1 - normal ; 2 - maximal)' );
  WRITELN('   s<password> : scramble with password [must be given]' );
  WRITELN('   o           : store date using the current system''s date');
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
    WRITELN('ERROR: ',SParam , ' is an invalid option.' );
  END;

BEGIN
  GetParameters       := FALSE;
  CompressProcess     := AddFiles;
  RecursiveSubFolders := FALSE;
  Update              := FALSE;
  Password            := '';
  CompressionType     := 2;
  StorePathNames      := 0;
  ArcDate             := 0;
  ArcFileSpec         := '';
  AddFileSpecs        := TStringList.Create;

  NParams := ParamCount;

  IF ( NParams > 0 ) THEN BEGIN
    IParam := 1;
    WHILE ( IParam <= NParams ) DO BEGIN
      SParam := ParamStr( IParam );
      IF ( ( SParam[ 1 ] = '/' ) OR ( SParam[ 1 ] = '-' ) ) THEN
        CASE SParam[ 2 ] OF
          'a','A' : CompressProcess := AddFiles;
          'u','U' : BEGIN CompressProcess := AddFiles; Update := TRUE; END;
          'm','M' : CompressProcess := MoveFiles;
          'o','O' : ArcDate := 1;
          'r','R' : RecursiveSubFolders := TRUE;
          'p'     : StorePathNames := 1;
          'P'     : StorePathNames := 2;
          'c','C' :
            IF (Length(Sparam)=3) THEN
              CASE SParam[ 3 ] OF
                '0' : CompressionType := 0;
                '1' : CompressionType := 1;
                '2' : CompressionType := 2;
                ELSE
                  WRITELN('ERROR: Invalid compresion level');
              END;
          's','S' :
            BEGIN
              Password := Copy(Sparam,3,length(Sparam)-2);
            END;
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
          AddFileSpecs.Add( SParam );
      INC( IParam );
    END;
    IF ( AddFileSpecs.Count = 0 ) THEN
      AddFileSpecs.Add( '*.*' );
    GetParameters := ( ArcFileSpec <> '' );
  END;
END;

BEGIN
  WRITELN( 'ARChiverCOMPressor '+ArcCOMPVersion+'  Copyright(c) 1998,1999 by Ivan Petrovic   '+ARCCOMPDate );
  WRITELN( 'Archive compression utility -- ZIP, CAB, LHA, BH (BlakHole)');
  WRITELN( '  Internet: http://ipsoft.cjb.net   Email: arccomp@ipsoft.cjb.net');
  WRITELN( '  Using ZipTV components: http://www.ziptv.com');
  WRITELN;
  IF GetParameters THEN
    ProcessFileSpec( ArcFileSpec )
  ELSE
    DisplayHelp;
END.
