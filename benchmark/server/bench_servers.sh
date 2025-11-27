/usr/bin/ab -n 100 -c 10 'http://172.20.32.144/index.html'
sleep 1
/usr/bin/ab -n 100 -c 10 'http://172.20.32.144/index.html'
sleep 1
/usr/bin/ab -n 100 -c 10 'http://172.20.32.144/index.html'
sleep 1
/usr/bin/ab -n 100 -c 10 'http://172.20.32.144/index.html'
sleep 1
/usr/bin/ab -n 100 -c 10 'http://172.20.32.144/index.html'

sleep 1
mysqlslap -a --concurrency=50 --number-of-queries 1000 --iterations=5 -uvpscfi -pvpscfi --host=172.20.32.144
sleep 1
mysqlslap -a --concurrency=50 --number-of-queries 1000 --iterations=5 -uvpscfi -pvpscfi --host=172.20.32.144
sleep 1
mysqlslap -a --concurrency=50 --number-of-queries 1000 --iterations=5 -uvpscfi -pvpscfi --host=172.20.32.144
sleep 1
mysqlslap -a --concurrency=50 --number-of-queries 1000 --iterations=5 -uvpscfi -pvpscfi --host=172.20.32.144
sleep 1
mysqlslap -a --concurrency=50 --number-of-queries 1000 --iterations=5 -uvpscfi -pvpscfi --host=172.20.32.144

sleep 1
ftp -n -v <upload_stress.cmd
sleep 1
ftp -n -v <download_stress.cmd
sleep 1
ftp -n -v <upload_stress.cmd
sleep 1
ftp -n -v <download_stress.cmd
sleep 1
ftp -n -v <upload_stress.cmd
sleep 1
ftp -n -v <download_stress.cmd
sleep 1
ftp -n -v <upload_stress.cmd
sleep 1
ftp -n -v <download_stress.cmd
sleep 1
ftp -n -v <upload_stress.cmd
sleep 1
ftp -n -v <download_stress.cmd
