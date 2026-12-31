# PhotoMasks

原生 `photomasks` 使用 ONNX Runtime CPU，基础分割也可通过 `--backend opencv` 使用 OpenCV DNN。按需准备有权使用的[模型文件](AIModels/README.md)，无需凑齐所有模型。详见[来源和许可](MODELS.md)。

~~~sh
photomasks verify
photomasks mask preview.jpg parts skin hair subject --feather 1.25
photomasks face preview.jpg face
photomasks point preview.jpg point --point 210 140 1 --point 10 10 0
photomasks pack preview.jpg combined face point
photomasks rank preview.jpg ranking --compare a.jpg b.jpg
~~~

输入使用与目标几何一致的 sRGB 预览，输出使用新目录。白色表示选中。导入前核对软边、人物身份和覆盖范围。部分结果返回 2，检查报告中的 `unavailable`。打包、导入已有蒙版不需要权重。

参阅[构建与命令](../README.md)、[编辑器导入](references/editors.md)、[模型说明](references/models.md)、[验证记录](references/validation-v2.md)和[研究进度](NEXT.md)。
