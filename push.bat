@echo off
rem Upload SMPL VOX changes to GitHub: double-click this file.
cd /d "%~dp0"

git add -A
git diff --cached --quiet
if errorlevel 1 (
    set /p MSG="Describe the changes (Enter = 'Update'): "
    if not defined MSG set MSG=Update
    call git commit -q -m "%%MSG%%"
    echo Committed.
) else (
    echo No new changes to commit.
)

echo Getting any changes made on GitHub...
git pull --rebase --autostash -q
if errorlevel 1 (
    echo.
    echo Could not merge with GitHub automatically. Nothing was uploaded.
    pause
    exit /b 1
)

echo Uploading...
git push
if errorlevel 1 (
    echo.
    echo Upload failed - see the message above.
) else (
    echo.
    echo Done. Your changes are on GitHub.
)
pause
