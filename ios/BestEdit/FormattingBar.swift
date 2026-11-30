import UIKit

enum EditorFont {
    static var family: String {
        get { UserDefaults.standard.string(forKey: "editorFontFamily") ?? "Helvetica" }
        set { UserDefaults.standard.set(newValue, forKey: "editorFontFamily") }
    }

    static var preferred: UIFont {
        let familyName = UIFont.familyNames.contains(family) ? family : "Helvetica"
        let descriptor = UIFontDescriptor(fontAttributes: [.family: familyName])
        return UIFontMetrics(forTextStyle: .body).scaledFont(
            for: UIFont(descriptor: descriptor, size: 17))
    }
}

final class EditorPane: UIStackView {
    // Use native view points for both rich text and caret/selection geometry.
    // WritingDocument handles the RTF scaling metadata at the file boundary.
    let textView = UITextView(usingTextLayoutManager: true)
    lazy var formattingBar = FormattingBar(editor: textView)
    var verticalBarChanged: ((Bool) -> Void)?

    init() {
        super.init(frame: .zero)
        textView.usesStandardTextScaling = false
        axis = .vertical
        alignment = .center
        addArrangedSubview(formattingBar)
        addArrangedSubview(textView)
        let fillWidth = textView.widthAnchor.constraint(equalTo: widthAnchor)
        fillWidth.priority = .defaultHigh
        NSLayoutConstraint.activate([
            formattingBar.widthAnchor.constraint(equalTo: widthAnchor),
            textView.widthAnchor.constraint(lessThanOrEqualToConstant: 760), fillWidth
        ])
        #if compiler(>=6.4)
            if #available(iOS 27.1, *) {
                registerForTraitChanges(UITraitCollection.systemTraitsAffectingVerticalBarEdge) {
                    (pane: EditorPane, _) in pane.reportVerticalBar()
                }
            }
        #endif
    }

    override func didMoveToWindow() {
        super.didMoveToWindow()
        if window != nil { reportVerticalBar() }
    }

    private func reportVerticalBar() {
        #if compiler(>=6.4)
            if #available(iOS 27.1, *) {
                DispatchQueue.main.async { [weak self] in
                    guard let self, window != nil else { return }
                    verticalBarChanged?(traitCollection.verticalBarEdge != .unspecified)
                }
            }
        #endif
    }

    required init(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }
}

final class FormattingBar: UIScrollView {
    static let barHeight: CGFloat = 44
    private weak var editor: UITextView?
    private let row = UIStackView()
    private let emphasisGroup = UIStackView()
    private let fontGroup = UIStackView()
    private let alignmentButtons = UIStackView()
    private let family = UIButton(type: .system)
    private let size = UIButton(type: .system)
    private lazy var sizeWidth = size.widthAnchor.constraint(equalToConstant: 44)
    private let alignment = UIButton(type: .system)
    private var emphasis: [UIButton] = []
    private var currentFont: UIFont?
    private var currentAlignment: NSTextAlignment?

    init(editor: UITextView) {
        self.editor = editor
        super.init(frame: .zero)
        backgroundColor = .secondarySystemBackground
        contentInsetAdjustmentBehavior = .never
        showsHorizontalScrollIndicator = false
        row.distribution = .equalSpacing
        row.isLayoutMarginsRelativeArrangement = true
        row.insetsLayoutMarginsFromSafeArea = false
        row.translatesAutoresizingMaskIntoConstraints = false
        addSubview(row)
        let height = heightAnchor.constraint(equalToConstant: Self.barHeight)
        height.priority = .defaultHigh
        NSLayoutConstraint.activate([
            height,
            row.leadingAnchor.constraint(equalTo: contentLayoutGuide.leadingAnchor),
            row.trailingAnchor.constraint(equalTo: contentLayoutGuide.trailingAnchor),
            row.topAnchor.constraint(equalTo: contentLayoutGuide.topAnchor),
            row.bottomAnchor.constraint(equalTo: contentLayoutGuide.bottomAnchor),
            row.heightAnchor.constraint(equalTo: frameLayoutGuide.heightAnchor),
            row.widthAnchor.constraint(greaterThanOrEqualTo: frameLayoutGuide.widthAnchor)
        ])
        row.addArrangedSubview(emphasisGroup)
        row.addArrangedSubview(fontGroup)
        installButtons()
    }

    private func installButtons() {
        for (label, icon, action) in [
            ("Bold", "bold", #selector(UIResponderStandardEditActions.toggleBoldface(_:))),
            ("Italic", "italic", #selector(UIResponderStandardEditActions.toggleItalics(_:))),
            (
                "Underline", "underline",
                #selector(UIResponderStandardEditActions.toggleUnderline(_:))
            )
        ] {
            let button = UIButton(type: .system)
            button.setImage(UIImage(systemName: icon), for: .normal)
            addButton(button, label: label, to: emphasisGroup)
            button.addAction(
                UIAction { [weak self] _ in self?.performEdit(action) }, for: .touchUpInside)
            emphasis.append(button)
        }
        for (button, label) in [(family, "Font"), (size, "Font size")] {
            var config = UIButton.Configuration.plain()
            config.indicator = .none
            config.baseForegroundColor = .label
            let padding: CGFloat = button === size ? 4 : 10
            config.contentInsets = .init(top: 0, leading: padding, bottom: 0, trailing: padding)
            config.background.backgroundColor = .tertiarySystemFill
            config.background.cornerRadius = 6
            config.background.backgroundInsets = .init(top: 6, leading: 0, bottom: 6, trailing: 0)
            button.configuration = config
            addButton(button, label: label, to: fontGroup)
            button.showsMenuAsPrimaryAction = true
        }
        size.setContentCompressionResistancePriority(.defaultHigh, for: .horizontal)
        sizeWidth.isActive = true
        addButton(alignment, label: "Paragraph alignment", to: row)
        alignment.showsMenuAsPrimaryAction = true
        for option in Self.alignments {
            let button = UIButton(type: .system)
            button.setImage(UIImage(systemName: option.symbol), for: .normal)
            addButton(button, label: option.title, to: alignmentButtons)
            button.addAction(
                UIAction { [weak self] _ in self?.changeAlignment(option.alignment) },
                for: .touchUpInside)
        }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func layoutSubviews() {
        let inset = min(30, max(8, floor(bounds.width / 32)))
        let gap = min(12, floor(bounds.width / 80))
        let margins = NSDirectionalEdgeInsets(top: 0, leading: inset, bottom: 0, trailing: inset)
        if row.directionalLayoutMargins != margins { row.directionalLayoutMargins = margins }
        if row.spacing != gap * 2 {
            row.spacing = gap * 2
            for group in [emphasisGroup, fontGroup, alignmentButtons] { group.spacing = gap }
        }
        let buttons = CGFloat(Self.alignments.count)
        let alignmentWidth = buttons * 44 + (buttons - 1) * gap
        let fittingSize = UIView.layoutFittingCompressedSize
        let needed =
            emphasisGroup.systemLayoutSizeFitting(fittingSize).width
            + fontGroup.systemLayoutSizeFitting(fittingSize).width + alignmentWidth
            + 2 * (inset + row.spacing)
        let alignmentControl: UIView = bounds.width >= needed ? alignmentButtons : alignment
        if alignmentControl.superview !== row {
            row.arrangedSubviews.last?.removeFromSuperview()
            row.addArrangedSubview(alignmentControl)
        }
        super.layoutSubviews()
    }

    private func addButton(_ button: UIButton, label: String, to group: UIStackView) {
        button.accessibilityLabel = label
        button.tintColor = .label
        button.widthAnchor.constraint(greaterThanOrEqualToConstant: 44).isActive = true
        button.setContentCompressionResistancePriority(.required, for: .horizontal)
        group.addArrangedSubview(button)
    }

    private func performEdit(_ action: Selector) {
        guard let editor, editor.isEditable else { return }
        editor.becomeFirstResponder()
        UIApplication.shared.sendAction(action, to: editor, from: self, for: nil)
        refresh()
    }

    func refresh() {
        guard let editor else { return }
        let attrs = editor.typingAttributes
        let font = attrs[.font] as? UIFont ?? EditorFont.preferred
        let traits = font.fontDescriptor.symbolicTraits
        let states = [
            traits.contains(.traitBold), traits.contains(.traitItalic),
            (attrs[.underlineStyle] as? NSNumber)?.intValue ?? 0 != 0
        ]
        for (button, selected) in zip(emphasis, states) {
            button.isSelected = selected
            button.tintColor = selected ? .systemBlue : .label
        }
        if currentFont != font {
            currentFont = font
            updateFontMenus(font)
        }
        let align = (attrs[.paragraphStyle] as? NSParagraphStyle)?.alignment ?? .natural
        if currentAlignment != align {
            currentAlignment = align
            updateAlignmentMenu(align)
        }
    }

    private func updateFontMenus(_ font: UIFont) {
        family.configuration?.title = font.familyName
        family.accessibilityValue = font.familyName
        family.menu = UIMenu(
            children: UIFont.familyNames.sorted().map { name in
                UIAction(title: name, state: font.familyName == name ? .on : .off) {
                    [weak self] _ in
                    guard let self, editor?.isEditable == true else { return }
                    EditorFont.family = name
                    changeFont { old in
                        let descriptor = old.fontDescriptor.withFamily(name)
                        let styled = descriptor.withSymbolicTraits(
                            old.fontDescriptor.symbolicTraits)
                        return UIFont(descriptor: styled ?? descriptor, size: old.pointSize)
                    }
                }
            })
        let points = font.pointSize.formatted()
        size.configuration?.title = points
        size.accessibilityValue = points
        let labelFont = size.titleLabel?.font ?? .preferredFont(forTextStyle: .body)
        sizeWidth.constant = max(
            44, ceil((points as NSString).size(withAttributes: [.font: labelFont]).width) + 8)
        let sizes: Set<CGFloat> = [
            9, 10, 11, 12, 14, 16, 17, 18, 20, 24, 28, 32, 36, 48, 64, 72, font.pointSize
        ]
        size.menu = UIMenu(
            children: sizes.sorted().map { points in
                UIAction(title: points.formatted(), state: font.pointSize == points ? .on : .off) {
                    [weak self] _ in
                    self?.changeFont { $0.withSize(points) }
                }
            })
    }

    private func changeFont(_ transform: (UIFont) -> UIFont) {
        updateAttributes { attributes in
            var result = attributes
            result[.font] = transform(attributes[.font] as? UIFont ?? EditorFont.preferred)
            return result
        }
    }

    private func changeAlignment(_ alignment: NSTextAlignment) {
        updateAttributes(wholeParagraphs: true) { attributes in
            let previous = attributes[.paragraphStyle] as? NSParagraphStyle
            let style =
                previous?.mutableCopy() as? NSMutableParagraphStyle ?? NSMutableParagraphStyle()
            style.alignment = alignment
            var result = attributes
            result[.paragraphStyle] = style
            return result
        }
    }

    private func updateAttributes(
        wholeParagraphs: Bool = false, _ transform: UITextAttributesConversionHandler
    ) {
        guard let editor, editor.isEditable else { return }
        editor.becomeFirstResponder()
        let selection = editor.selectedRange
        let range =
            wholeParagraphs ? (editor.text as NSString).paragraphRange(for: selection) : selection
        let typing = transform(editor.typingAttributes)
        if range.length > 0 {
            if range != selection { editor.selectedRange = range }
            editor.updateTextAttributes(conversionHandler: transform)
            if range != selection { editor.selectedRange = selection }
        }
        // UIKit converts each selected run but can retain stale typing
        // attributes for the next formatting command or inserted character.
        editor.typingAttributes = typing
        refresh()
    }

    private struct AlignmentOption {
        let alignment: NSTextAlignment
        let title: String
        let symbol: String
    }

    private static let alignments = [
        AlignmentOption(alignment: .left, title: "Align left", symbol: "text.alignleft"),
        AlignmentOption(alignment: .center, title: "Center", symbol: "text.aligncenter"),
        AlignmentOption(alignment: .right, title: "Align right", symbol: "text.alignright"),
        AlignmentOption(alignment: .justified, title: "Justify", symbol: "text.justify")
    ]

    private func updateAlignmentMenu(_ current: NSTextAlignment) {
        let options = Self.alignments
        let selected =
            options.first { $0.alignment == current }
            ?? options[effectiveUserInterfaceLayoutDirection == .rightToLeft ? 2 : 0]
        for (option, view) in zip(options, alignmentButtons.arrangedSubviews) {
            guard let button = view as? UIButton else { continue }
            button.isSelected = option.alignment == selected.alignment
            button.tintColor = button.isSelected ? .systemBlue : .label
        }
        alignment.setImage(UIImage(systemName: selected.symbol), for: .normal)
        alignment.accessibilityValue = selected.title
        alignment.menu = UIMenu(
            children: options.map { option in
                UIAction(
                    title: option.title, image: UIImage(systemName: option.symbol),
                    state: option.alignment == selected.alignment ? .on : .off
                ) { [weak self] _ in
                    self?.changeAlignment(option.alignment)
                }
            })
    }
}
