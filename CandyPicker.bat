@echo off
rem Opens the candy picker in your browser: which candy models are in the game, where each spawns and
rem what it is worth. Saving writes game\assets\candy_config.json. Close this window to stop it.
py -3.13 "%~dp0tools\candy_picker.py" %*
if errorlevel 1 pause
