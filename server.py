# 智能音乐服务器快捷方式
# 此文件是server_fixed_new.py的快捷方式
import sys
import os

# 添加当前目录到路径
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

# 导入并运行修复后的服务器
from server_fixed_new import app, scan_music_directory

if __name__ == '__main__':
    # 扫描音乐目录
    scan_music_directory()

    # 启动服务器
    host = '0.0.0.0'
    port = 5000

    print(f"🎵 智能音乐服务器启动 v2.0")
    print(f"✨ 支持ESP32-CAM硬件 + 语音控制")
    print(f"📡 本地地址: http://localhost:{port}")
    print(f"📡 局域网地址: http://192.168.10.103:{port}")
    print(f"🎤 语音助手: http://192.168.10.103:{port}/voice/assistant")
    print(f"🔧 硬件状态: http://192.168.10.103:{port}/api/hardware/status")
    print(f"🎵 搜索示例: http://192.168.10.103:{port}/search?name=周杰伦")
    print("按 Ctrl+C 停止")

    app.run(host=host, port=port, debug=True)
