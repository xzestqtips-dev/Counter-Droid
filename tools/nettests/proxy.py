import socket,threading,random,sys,time,heapq
loss=float(sys.argv[1]); delay=float(sys.argv[2])/1000; jit=float(sys.argv[3])/1000; lport=int(sys.argv[4])
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.bind(("127.0.0.1",lport))
ups={}; lock=threading.Lock()
def fwd(sock,data,addr):
    if random.random()<loss: return
    d=delay+random.random()*jit
    threading.Timer(d,lambda:sock.sendto(data,addr)).start()
def up_reader(us,client):
    while True:
        try: data,_=us.recvfrom(65535)
        except: return
        fwd(s,data,client)
while True:
    data,client=s.recvfrom(65535)
    with lock:
        if client not in ups:
            us=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); us.bind(("127.0.0.1",0)); ups[client]=us
            threading.Thread(target=up_reader,args=(us,client),daemon=True).start()
    fwd(ups[client],data,("127.0.0.1",40000))
