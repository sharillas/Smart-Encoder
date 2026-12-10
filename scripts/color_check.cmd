@echo off
REM Rede de seguranca de cor: verifica que nenhum codec troca canais R/G/B.
REM Requer Python + Pillow e o deploy feito (dist\SmartEncoder) para o ffmpeg/helper.
python "%~dp0color_check.py"
