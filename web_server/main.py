from typing import Union
from fastapi import FastAPI, WebSocket, WebSocketDisconnect
from fastapi.staticfiles import StaticFiles

# 创建 FastAPI 应用实例
app = FastAPI()

# 挂载静态文件目录，浏览器可通过 /static/... 访问 home.html、js 库等前端资源
app.mount("/static", StaticFiles(directory="static"), name="static")

# 全局变量：保存各客户端当前的 WebSocket 连接对象，初始化为 None 防止未连接时访问报错
esp_audio_conn = None      # ESP32 端音频通道连接
browser_audio_conn = None  # 浏览器端音频通道连接
browser_image_conn = None  # 浏览器端视频图像通道连接


# 测试根路由：用于验证 HTTP 服务是否正常启动
@app.get("/")
def read_root():
    return {"Hello": "World"}


# 测试带参路由（框架默认示例，可保留）
@app.get("/items/{item_id}")
def read_item(item_id: int, q: Union[str, None] = None):
    return {"item_id": item_id, "q": q}


# WebSocket 路由 1：接收 ESP32 上传的麦克风音频流，并转发给浏览器播放
@app.websocket("/ws/esp_audio")
async def process_esp_audio(websocket: WebSocket):
    global esp_audio_conn
    # 接受客户端 WebSocket 握手连接
    await websocket.accept()
    print("connection from esp32(audio)")
    # 记录当前 ESP32 音频连接，供浏览器下行音频转发使用
    esp_audio_conn = websocket
    try:
        while True:
            # 持续接收 ESP32 发来的二进制 PCM 音频数据
            data = await websocket.receive_bytes()
            # 如果浏览器端音频通道已建立，则直接在内存中转发给浏览器
            if browser_audio_conn is not None:
                try:
                    await browser_audio_conn.send_bytes(data)
                except Exception:
                    pass
    except WebSocketDisconnect:
        # 捕获 ESP32 主动断开或网络异常断开
        print("esp32(audio) disconnected")
    finally:
        # 断开后清理全局连接引用，避免向已失效的套接字发送数据
        if esp_audio_conn == websocket:
            esp_audio_conn = None


# WebSocket 路由 2：接收 ESP32 摄像头推送的 JPEG 图像帧，并直推给浏览器渲染
@app.websocket("/ws/esp_image")
async def websocket_camera(websocket: WebSocket):
    await websocket.accept()
    print("conn from esp32(image)")
    try:
        while True:
            # 持续接收 ESP32 发来的二进制 JPEG 图片帧
            data = await websocket.receive_bytes()
            # 如果浏览器端图像通道已建立，则直接在内存中推送给浏览器（无需写硬盘）
            if browser_image_conn is not None:
                try:
                    await browser_image_conn.send_bytes(data)
                except Exception:
                    pass
    except WebSocketDisconnect:
        print("esp32(image) disconnected")


# WebSocket 路由 3：接收浏览器麦克风采集的语音数据，并转发给 ESP32 扬声器播放
@app.websocket("/ws/browser_audio")
async def websocket_audio_to_browser(websocket: WebSocket):
    global browser_audio_conn
    await websocket.accept()
    print("conn from browser(audio)")
    # 记录当前浏览器音频连接，供 ESP32 上行音频转发使用
    browser_audio_conn = websocket
    try:
        while True:
            # 持续接收浏览器发来的二进制 PCM 音频数据
            data = await websocket.receive_bytes()
            # 如果 ESP32 端音频通道已建立，则转发给 ESP32
            if esp_audio_conn is not None:
                try:
                    await esp_audio_conn.send_bytes(data)
                except Exception:
                    pass
    except WebSocketDisconnect:
        print("browser(audio) disconnected")
    finally:
        # 浏览器关闭或刷新页面时释放连接引用
        if browser_audio_conn == websocket:
            browser_audio_conn = None


# WebSocket 路由 4：供浏览器建立视频图像接收通道（由 /ws/esp_image 路由向其推送画面）
@app.websocket("/ws/browser_image")
async def websocket_image_to_browser(websocket: WebSocket):
    global browser_image_conn
    await websocket.accept()
    print("conn from browser(image)")
    # 保存浏览器图像连接对象，方便 ESP32 推流协程直接调用 send_bytes
    browser_image_conn = websocket
    try:
        while True:
            # 保持连接挂起并监听心跳/断开事件，直到浏览器关闭连接触发 WebSocketDisconnect
            await websocket.receive_text()
    except WebSocketDisconnect:
        print("browser(image) disconnected")
    finally:
        # 浏览器断开后置空全局变量
        if browser_image_conn == websocket:
            browser_image_conn = None