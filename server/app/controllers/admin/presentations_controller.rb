class Admin::PresentationsController < Admin::ApplicationController
  before_action :set_presentation, only: %i[show edit update destroy]

  def index
    @presentations = Presentation.includes(:translations).order(updated_at: :desc)
  end

  def show
    @translation = @presentation.translation_for(params[:locale]) || @presentation.default_translation
  end

  def new
    @presentation = Presentation.new
    @presentation.translations.build(locale: I18n.default_locale.to_s)
  end

  def create
    @presentation = Presentation.new(create_params)

    if @presentation.save
      redirect_to admin_presentation_path(@presentation, locale: @presentation.default_locale), notice: "Presentation created."
    else
      @presentation.translations.build(locale: I18n.default_locale.to_s) if @presentation.translations.empty?
      render :new, status: :unprocessable_content
    end
  end

  def edit
  end

  def update
    if @presentation.update(update_params)
      redirect_to admin_presentation_path(@presentation), notice: "Presentation CSS updated."
    else
      render :edit, status: :unprocessable_content
    end
  end

  def destroy
    @presentation.destroy
    redirect_to admin_presentations_path, notice: "Presentation deleted.", status: :see_other
  end

  private
    def set_presentation
      @presentation = Presentation.includes(:translations).find(params[:id])
    end

    def create_params
      params.expect(presentation: [ :css, translations_attributes: [ %i[locale title body] ] ])
    end

    def update_params
      params.expect(presentation: %i[css])
    end
end
