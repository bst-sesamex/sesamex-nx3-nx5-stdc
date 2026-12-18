# 保存预测结果

def save_pred(preds, sv_path, names):
    # 使用与C++版本相同的固定调色板（注意：C++是BGR顺序，这里转换为RGB）
    # 原始C++调色板: {128,64,128}, {244,35,232}, ... 转换为RGB顺序
    default_pal = [
        [128, 64, 128],    # 原{128,64,128} -> RGB保持不变
        [232, 35, 244],    # 原{244,35,232} -> BGR转RGB
        [70, 70, 70],      # 原{70,70,70}
        [156, 102, 102],   # 原{102,102,156}
        [153, 153, 190],   # 原{190,153,153}
        [153, 153, 153],   # 原{153,153,153}
        [30, 170, 250],    # 原{250,170,30}
        [0, 220, 220],     # 原{220,220,0}
        [35, 142, 107],    # 原{107,142,35}
        [152, 251, 152],   # 原{152,251,152}
        [180, 130, 70],    # 原{70,130,180}
        [60, 20, 220],     # 原{220,20,60}
        [0, 0, 255],       # 原{255,0,0}
        [142, 0, 0],       # 原{0,0,142}
        [70, 0, 0],        # 原{0,0,70}
        [100, 60, 0],      # 原{0,60,100}
        [100, 80, 0],      # 原{0,80,100}
        [230, 0, 0],       # 原{0,0,230}
        [32, 11, 119]      # 原{119,11,32}
    ]
    
    # 转换为numpy数组，类型为uint8
    palette = np.array(default_pal, dtype=np.uint8)
    
    # 处理预测结果，获取类别索引
    preds = np.asarray(np.argmax(preds, axis=1), dtype=np.uint8)
    preds = preds.squeeze()  # 移除单维度
    
    # 创建彩色掩码
    height, width = preds.shape
    colored_mask = np.zeros((height, width, 3), dtype=np.uint8)
    
    # 应用调色板映射
    for h in range(height):
        for w in range(width):
            class_id = preds[h, w]
            if class_id < len(palette):
                colored_mask[h, w] = palette[class_id]
            else:
                # 超过19类的用灰色表示
                colored_mask[h, w] = [128, 128, 128]
    
    # 保存彩色分割图
    save_img = Image.fromarray(colored_mask)
    save_path = os.path.join(sv_path, f'{names[0]}_mask.png')
    save_img.save(save_path)

# 推理预处理
def preprocess_image_keep_ratio(img_path, input_size=(6440,480), mean=(0.3257, 0.3690, 0.3223), std=(0.2112,0.2148,0.2115)):
# 按比例缩放+中心裁剪,使图像大小符合模型输入,同时保持原始比例

    img = Image.open(img_path).convert("RGB")
    orig w, orig h = img.size
    target_w, target_h = input_size
    计算缩放比例(fitsmallerside)
    scale=max(target_w/orig_w, target_h/orig_h)
    new w = int(orig w * scale)
    new h = int(orig h * scale)
    img resized = img.resize((new w, new h), Image.BILINEAR)
    #中心裁剪到目标大小
    left=(new w - target_w)// 2
    top=(new h - target_h)// 2
    right = left
    bottom=top
    target_w
    target_hi
    img_cropped = img_resized.crop((left, top, right, bottom))
    # ToTensor + Normalize
    img_np = np.array(img_cropped).astype(np.float32)
    img_np =  img_np / 255.0
    img_np = (img_np - mean)/std
    
    mean_c = (83.0535,94.095, 82.1865)
    scale = (0.0185546875)
    img_np = (img_np - mean_c) * scale


    img_np = img_np.transpose(2,0,1) # HWC -> CHW
    tensor = np.expand dims(img_np, axis=0).astype(np.float32) # (1,3,H,W)
    return tensor

# ONNX推理
def run_inference(onnx_path, input_images, save_dir):
    os.makedirs(save dir, exist_ok=True)
    ort.set_default_logger_severity(3)
    bst_so_path = "/wh-bsnn/minjie.chang/bstnn_repo/debug/bstnnx/.setuptools-cmake-build//bstn
    try:
        session = ort.InferenceSession(onnx_path, providers=['CPUExecutionProvider'])

    except:
        so = ort.SessionOptions()
        so.register_custom_ops_library(bst_so_path)
        session = ort.InferenceSession(onnx_path,so, provideers=['CPUExecutionProvider'])
    input_name=session.get_inputs()[0].name
    preds = session.run(None,{input_name: input_images})[0]
    # import pdb;pdb.set_trace()
    names = [f"img_{i}" for i in range(input_images.shape[0])]
    save_pred(preds,save dir,names)

# 主程序
if __name__=="__main__":
    onnx_path ="/datal/minjie.chang/bst demo/FlashOCC-master/woork dirs/stdc/compiler"
    save dir= "./vis_stdc_output_quant"
    os.makedirs(save dir, exist ok=True)
    #图片列表
    img list=
    input_batch=
    #批量处理图片
    ["./munich_00000000019_leftImg8bit.png"]
    for img path in img list:
        tensor = preprocess_image_keep_ratio(img_path, input_size=(640,480))
        input_batch.append(tensor)
    input_batch= np.concatenate(input_batch,axis=0) #(N,3,H,W)
    run_inference(onnx_path, input_batch,save_dir)
    print(f"推理结果已保存到{save dir}")