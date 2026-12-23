gcc -DREADER_CPU=1 -DWRITER_CPU=0 queue-threads2.c queue_spin.c my_sync.c -o spin_10
gcc -DREADER_CPU=1 -DWRITER_CPU=0 queue-threads2.c queue_mutex.c my_sync.c -o mutex_10
gcc -DREADER_CPU=1 -DWRITER_CPU=1 queue-threads2.c queue_spin.c my_sync.c -o spin_11
gcc -DREADER_CPU=1 -DWRITER_CPU=1 queue-threads2.c queue_mutex.c my_sync.c -o mutex_11

time timeout 5 ./spin_10 1000
time timeout 5 ./mutex_10 1000
time timeout 5 ./spin_11 1000
time timeout 5 ./mutex_11 1000

time timeout 5 ./spin_10 1000000
time timeout 5 ./mutex_10 1000000
time timeout 5 ./spin_11 1000000
time timeout 5 ./mutex_11 1000000
