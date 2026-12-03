@echo off
rem Puente web para Viru OS: dejalo abierto mientras usas el navegador de viru (host desde la VM: 10.0.2.2:8080)
python tools\viru-proxy.py 8080 || py tools\viru-proxy.py 8080
pause
