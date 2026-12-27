// From https://cruip.com/demos/venus/

(function () {
  const doc = document
  const rootEl = doc.documentElement
  const body = doc.body

  rootEl.classList.remove('no-js')
  rootEl.classList.add('js')

  window.addEventListener('load', function () {
    body.classList.add('is-loaded')
  })

  let reducedMotion = false;
  {
    const mediaQuery = window.matchMedia("(prefers-reduced-motion: reduce)");
    reducedMotion = (!mediaQuery || mediaQuery.matches);
  }

  window.toggleWhy = function () {
    document.getElementById("showWhy").style.display = "none";
    document.getElementById("whyDiv").style.display = "block";
  }

  document.getElementById("getStartedBtn").onclick = function() {
    document.getElementById('compatibility').scrollIntoView({
      behavior: reducedMotion ? 'instant' : 'smooth'
    });
  }

  if (!reducedMotion) {

    // Particle animation: some dots are big.LITTLE pairs (a big dot with a little one orbiting it)
    const widthScale = function (w) {
      return Math.min(2.2, Math.max(1, w / 1200))
    }

    const mouse = { x: 0, y: 0 }
    window.addEventListener('mousemove', function (e) {
      mouse.x = e.clientX
      mouse.y = e.clientY
    })

    let Bubble = function (parentNode) {
      let self = this
      self.parentNode = parentNode
      self.getCanvasSize()
      self.randomise()
    }

    Bubble.prototype.getCanvasSize = function () {
      let self = this
      self.canvasWidth = self.parentNode.clientWidth
      self.canvasHeight = self.parentNode.clientHeight
    }

    Bubble.prototype.generateDecimalBetween = function (min, max) {
      return (Math.random() * (min - max) + max).toFixed(2)
    }

    Bubble.prototype.update = function () {
      let self = this
      self.translateX = self.translateX - self.movementX
      self.translateY = self.translateY - self.movementY
      self.posX += ((mouse.x / (self.staticity / self.magnetism)) - self.posX) / self.smoothFactor
      self.posY += ((mouse.y / (self.staticity / self.magnetism)) - self.posY) / self.smoothFactor

      if (self.translateY + self.posY < 0 || self.translateX + self.posX < 0 || self.translateX + self.posX > self.canvasWidth) {
        self.randomise()
        self.translateY = self.canvasHeight
      }
    }

    Bubble.prototype.randomise = function () {
      let self = this
      self.colors = ['237,120,43', '255,84,32', '255,200,80', '255,236,170'] // the logo's LED colors
      self.velocity = 30 // Bubble levitation velocity (the higher the slower)
      self.smoothFactor = 50 // The higher, the smoother
      self.staticity = 30 // Increase value to make bubbles move slower on mousemove
      self.magnetism = 0.1 + Math.random() * 4
      self.color = self.colors[Math.floor(Math.random() * self.colors.length)]
      self.alpha = self.generateDecimalBetween(5, 9) / 10
      self.paired = Math.random() < 0.4
      self.size = self.paired ? self.generateDecimalBetween(2.5, 3.5) : self.generateDecimalBetween(1.5, 3)
      self.little = Math.max(1.2, self.size * 0.45)
      self.orbit = self.size * 2.6
      self.angle = Math.random() * 2 * Math.PI
      self.spin = (Math.random() < 0.5 ? -1 : 1) * (0.01 + Math.random() * 0.015)
      self.posX = 0
      self.posY = 0
      self.movementX = self.generateDecimalBetween(-2, 2) / self.velocity
      self.movementY = self.generateDecimalBetween(1, 20) / self.velocity
      self.translateX = self.generateDecimalBetween(0, self.canvasWidth)
      self.translateY = self.generateDecimalBetween(0, self.canvasHeight)
    }

    let Background = function (selector) {
      let self = this
      self.canvas = document.getElementById(selector)
      self.ctx = this.canvas.getContext('2d')
    }

    Background.prototype.start = function () {
      let self = this
      self.canvasSize()
      window.addEventListener('resize', function () {
        self.canvasSize()
      })
      self.bubblesList = []
      self.generateBubbles()
      // Only draw while it is on screen
      self.frame = 0
      new IntersectionObserver(function (entries) {
        cancelAnimationFrame(self.frame)
        self.frame = 0
        if (entries[entries.length - 1].isIntersecting) self.animate()
      }).observe(self.canvas)
    }

    Background.prototype.canvasSize = function () {
      let self = this
      self.container = self.canvas.parentNode
      // Re-read every time: it changes with browser zoom or when moving between monitors
      self.dpr = window.devicePixelRatio || 1
      // Determine window width and height
      self.w = self.container.offsetWidth
      self.h = self.container.offsetHeight
      self.wdpi = self.w * self.dpr
      self.hdpi = self.h * self.dpr
      // Set canvas width and height
      self.canvas.width = self.wdpi
      self.canvas.height = self.hdpi
      // Set width and height attributes
      self.canvas.style.width = self.w + 'px'
      self.canvas.style.height = self.h + 'px'
      // Scale down canvas
      self.ctx.scale(self.dpr, self.dpr)
      self.scale = widthScale(self.w)
      if (self.bubblesList) {
        self.bubblesList.forEach(function (bubble) { bubble.getCanvasSize() })
        self.generateBubbles()
      }
    }

    Background.prototype.animate = function () {
      let self = this
      self.ctx.clearRect(0, 0, self.canvas.clientWidth, self.canvas.clientHeight)
      const k = self.scale
      self.bubblesList.forEach(function (bubble) {
        bubble.update()
        self.ctx.translate(bubble.translateX, bubble.translateY)
        self.ctx.beginPath()
        self.ctx.arc(bubble.posX, bubble.posY, bubble.size * k, 0, 2 * Math.PI)
        self.ctx.fillStyle = 'rgba(' + bubble.color + ',' + bubble.alpha + ')'
        self.ctx.shadowColor = 'rgba(' + bubble.color + ',' + (bubble.alpha * 0.9) + ')'
        self.ctx.shadowBlur = bubble.size * 4 * k * self.dpr
        self.ctx.fill()
        if (bubble.paired) {
          bubble.angle += bubble.spin
          const orbit = bubble.orbit * k
          self.ctx.beginPath()
          self.ctx.arc(bubble.posX + Math.cos(bubble.angle) * orbit, bubble.posY + Math.sin(bubble.angle) * orbit, bubble.little * k, 0, 2 * Math.PI)
          self.ctx.fill()
        }
        self.ctx.setTransform(self.dpr, 0, 0, self.dpr, 0, 0)
      })
      /* global requestAnimationFrame */
      self.frame = requestAnimationFrame(this.animate.bind(this))
    }

    Background.prototype.addBubble = function (bubble) {
      return this.bubblesList.push(bubble)
    }

    // Tops up or trims the list to the density for the current width
    Background.prototype.generateBubbles = function () {
      let self = this
      const target = self.bubbleDensity()
      while (self.bubblesList.length < target) {
        self.addBubble(new Bubble(self.canvas.parentNode))
      }
      self.bubblesList.length = target
    }

    Background.prototype.bubbleDensity = function () {
      return Math.round(15 * this.scale)
    }

    window.addEventListener('load', function () {
      const heroParticles = new Background('hero-particles')
      const footerParticles = new Background('footer-particles')
      heroParticles.start()
      footerParticles.start()
    })
  }

  document.querySelectorAll("button.accordion").forEach((el) => {
    el.addEventListener("click", function() {
      this.setAttribute("aria-expanded", this.classList.toggle("active"));
      const panel = this.nextElementSibling;
      panel.style.maxHeight = panel.style.maxHeight ? null : (panel.scrollHeight + "px");
    });
  });

  // ma perché?
  if (!window.chrome) {
    document.querySelectorAll("ul > li > ruby > rt > span").forEach(el => el.style.bottom = '-8px');
  }

}())
