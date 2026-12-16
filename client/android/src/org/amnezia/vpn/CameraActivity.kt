package org.amnezia.vpn

import android.Manifest
import android.annotation.SuppressLint
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.RectF
import android.os.Bundle
import android.util.Size
import android.view.MotionEvent.ACTION_DOWN
import android.view.MotionEvent.ACTION_UP
import android.view.View
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.result.contract.ActivityResultContracts.RequestPermission
import androidx.camera.core.Camera
import androidx.camera.core.CameraSelector
import androidx.camera.core.ExperimentalGetImage
import androidx.camera.core.FocusMeteringAction
import androidx.camera.core.FocusMeteringAction.FLAG_AE
import androidx.camera.core.FocusMeteringAction.FLAG_AF
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.Preview
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.view.TransformExperimental
import androidx.camera.view.transform.CoordinateTransform
import androidx.camera.view.transform.ImageProxyTransformFactory
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.doOnLayout
import androidx.core.view.updateLayoutParams
import androidx.core.view.updatePadding
import com.google.mlkit.vision.barcode.BarcodeScannerOptions.Builder
import com.google.mlkit.vision.barcode.BarcodeScanning
import com.google.mlkit.vision.barcode.common.Barcode
import com.google.mlkit.vision.common.InputImage
import org.amnezia.vpn.databinding.CameraPreviewBinding
import org.amnezia.vpn.qt.QtAndroidController
import org.amnezia.vpn.util.Log
import kotlin.math.roundToInt

private const val TAG = "CameraActivity"

const val EXTRA_SCANNER_TITLE = "org.amnezia.vpn.SCANNER_TITLE"
const val EXTRA_SCANNER_HINT = "org.amnezia.vpn.SCANNER_HINT"
const val EXTRA_DEVICE_TRANSFER = "org.amnezia.vpn.DEVICE_TRANSFER"

private const val SCAN_AREA_VIEWPORT = 390f
private const val SCAN_HOLE_INSET = 50f
private const val BOTTOM_PANEL_MIN_HEIGHT_DP = 200
private val ANALYSIS_RESOLUTION = Size(1920, 1080)

class CameraActivity : ComponentActivity() {

    private lateinit var viewBinding: CameraPreviewBinding
    private lateinit var cameraProvider: ProcessCameraProvider

    private val isDeviceTransfer: Boolean
        get() = intent.getBooleanExtra(EXTRA_DEVICE_TRANSFER, false)

    private val hint: String
        get() = intent.getStringExtra(EXTRA_SCANNER_HINT).orEmpty()

    private var isTorchEnabled = false

    // optimization
    private val checkedBarcodes = hashSetOf<String>()

    @ExperimentalGetImage
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        viewBinding = CameraPreviewBinding.inflate(layoutInflater)
        setContentView(viewBinding.root)

        showScannerChrome()

        checkPermissions(onSuccess = ::startCamera, onFail = ::finish)
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        checkedBarcodes.clear()
        showScannerTexts()
    }

    private fun showScannerTexts() {
        viewBinding.scannerTitle.text = intent.getStringExtra(EXTRA_SCANNER_TITLE)
        showScanProgress("", 0f)
    }

    private fun showScannerChrome() {
        showScannerTexts()
        with(viewBinding) {
            scannerBack.setOnClickListener { finish() }

            scannerChrome.doOnLayout { chrome ->
                val bottomPanelMinHeight = (BOTTOM_PANEL_MIN_HEIGHT_DP * resources.displayMetrics.density).toInt()
                val availableHeight =
                    chrome.height - scannerTopBar.height - scannerBottomPanel.paddingBottom - bottomPanelMinHeight
                val side = minOf(chrome.width, availableHeight).coerceAtLeast(0)
                scannerScanArea.updateLayoutParams {
                    width = side
                    height = side
                }
            }

            ViewCompat.setOnApplyWindowInsetsListener(scannerChrome) { _, insets ->
                val systemBars = insets.getInsets(WindowInsetsCompat.Type.systemBars())
                scannerTopBar.updatePadding(top = systemBars.top)
                scannerBottomPanel.updatePadding(bottom = systemBars.bottom)
                insets
            }
        }
    }

    private fun bindTorchButton(camera: Camera) {
        if (!camera.cameraInfo.hasFlashUnit()) {
            return
        }
        with(viewBinding.scannerTorch) {
            visibility = View.VISIBLE
            setOnClickListener {
                isTorchEnabled = !isTorchEnabled
                camera.cameraControl.enableTorch(isTorchEnabled)
            }
        }
    }

    private fun scanHoleInViewFinder(): RectF {
        val scanArea = viewBinding.scannerScanArea
        val scanAreaLocation = IntArray(2).also(scanArea::getLocationInWindow)
        val viewFinderLocation = IntArray(2).also(viewBinding.viewFinder::getLocationInWindow)
        val left = (scanAreaLocation[0] - viewFinderLocation[0]).toFloat()
        val top = (scanAreaLocation[1] - viewFinderLocation[1]).toFloat()
        val inset = scanArea.width * SCAN_HOLE_INSET / SCAN_AREA_VIEWPORT
        return RectF(left + inset, top + inset, left + scanArea.width - inset, top + scanArea.height - inset)
    }

    @OptIn(TransformExperimental::class)
    private fun scanHoleInImage(imageProxy: ImageProxy): RectF? {
        val previewTransform = viewBinding.viewFinder.outputTransform ?: return null
        val imageTransform = ImageProxyTransformFactory()
            .apply { isUsingRotationDegrees = true }
            .getOutputTransform(imageProxy)
        return scanHoleInViewFinder().also { CoordinateTransform(previewTransform, imageTransform).mapRect(it) }
    }

    private fun barcodeFilter(imageProxy: ImageProxy): (Barcode) -> Boolean {
        val scanHole = scanHoleInImage(imageProxy) ?: return { false }
        return { barcode -> barcode.isCenteredIn(scanHole) }
    }

    private fun Barcode.isCenteredIn(area: RectF): Boolean {
        val box = boundingBox ?: return false
        return area.contains(box.exactCenterX(), box.exactCenterY())
    }

    private fun checkPermissions(onSuccess: () -> Unit, onFail: () -> Unit) {
        if (checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
            onSuccess()
        } else {
            val requestPermissionLauncher =
                registerForActivityResult(RequestPermission()) { isGranted ->
                    if (isGranted) {
                        Toast.makeText(this, "Camera permission granted", Toast.LENGTH_SHORT).show()
                        onSuccess()
                    } else {
                        Toast.makeText(this, "Camera permission denied", Toast.LENGTH_SHORT).show()
                        onFail()
                    }
                }
            requestPermissionLauncher.launch(Manifest.permission.CAMERA)
        }
    }

    @ExperimentalGetImage
    private fun startCamera() {
        val cameraProviderFuture = ProcessCameraProvider.getInstance(this)

        cameraProviderFuture.addListener({
            cameraProvider = cameraProviderFuture.get()
            bindPreview()
            bindImageAnalysis()
        }, ContextCompat.getMainExecutor(this))
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun bindPreview() {
        val viewFinder = viewBinding.viewFinder
        val preview = Preview.Builder().build().also {
            it.setSurfaceProvider(viewFinder.surfaceProvider)
        }

        val camera = cameraProvider.bindToLifecycle(this, CameraSelector.DEFAULT_BACK_CAMERA, preview)
        bindTorchButton(camera)

        viewFinder.setOnTouchListener { _, motionEvent ->
            when (motionEvent.action) {
                ACTION_DOWN -> true
                ACTION_UP -> {
                    val point = viewFinder
                        .meteringPointFactory.createPoint(motionEvent.x, motionEvent.x)

                    val action = FocusMeteringAction
                        .Builder(point, FLAG_AF or FLAG_AE).build()

                    camera.cameraControl.startFocusAndMetering(action)
                    true
                }

                else -> false
            }
        }
    }

    @ExperimentalGetImage
    private fun bindImageAnalysis() {
        val imageAnalysis = ImageAnalysis.Builder()
            .setResolutionSelector(
                ResolutionSelector.Builder()
                    .setResolutionStrategy(
                        ResolutionStrategy(ANALYSIS_RESOLUTION, ResolutionStrategy.FALLBACK_RULE_CLOSEST_LOWER_THEN_HIGHER)
                    )
                    .build()
            )
            .build()

        cameraProvider.bindToLifecycle(this, CameraSelector.DEFAULT_BACK_CAMERA, imageAnalysis)

        val barcodeScanner = BarcodeScanning.getClient(
            Builder()
                .setBarcodeFormats(Barcode.FORMAT_QR_CODE)
                .build()
        )

        imageAnalysis.setAnalyzer(ContextCompat.getMainExecutor(this)) { imageProxy ->
            val isAcceptedBarcode = barcodeFilter(imageProxy)
            imageProxy.image?.let { InputImage.fromMediaImage(it, imageProxy.imageInfo.rotationDegrees) }
                ?.let { image ->
                    barcodeScanner.process(image).addOnSuccessListener { barcodes ->
                        barcodes.firstOrNull(isAcceptedBarcode)?.let { barcode ->
                            barcode.displayValue?.let { code ->
                                if (code.isNotEmpty() && code !in checkedBarcodes) {
                                    val isAccepted = if (isDeviceTransfer) {
                                        QtAndroidController.decodeDeviceTransferQrCode(code)
                                    } else {
                                        QtAndroidController.decodeQrCode(code)
                                    }
                                    if (isAccepted) {
                                        barcodeScanner.close()
                                        stopCamera()
                                    } else if (!isDeviceTransfer) {
                                        showScanProgress(
                                            QtAndroidController.qrCodeScanProgress(),
                                            QtAndroidController.qrCodeScanProgressValue()
                                        )
                                    }
                                    checkedBarcodes.add(code)
                                }
                            }
                        }
                    }.addOnFailureListener {
                        Log.e(TAG, "Processing QR code image failed: ${it.message}")
                    }.addOnCompleteListener {
                        imageProxy.close()
                    }
                }
        }
    }

    private fun showScanProgress(text: String, value: Float) {
        viewBinding.scannerHint.text = if (text.isEmpty()) hint else "$hint\n$text"
        with(viewBinding.scannerProgress) {
            visibility = if (text.isEmpty()) View.GONE else View.VISIBLE
            progress = (value * max).roundToInt()
        }
    }

    private fun stopCamera() {
        cameraProvider.unbindAll()
        finish()
    }
}
