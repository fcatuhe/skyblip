class Admin::Presentations::TranslationsController < Admin::ApplicationController
  before_action :set_presentation
  before_action :set_translation, only: %i[edit update destroy]

  def new
    requested = params[:locale].to_s
    locale = requested.in?(@presentation.available_new_locales) ? requested : @presentation.available_new_locales.first
    @translation = @presentation.translations.build(locale:)
  end

  def create
    @translation = @presentation.translations.build(create_params)

    if @translation.save
      notify_presentation_updated
      redirect_to admin_presentation_path(@presentation, locale: @translation.locale), notice: "Language added."
    else
      render :new, status: :unprocessable_content
    end
  end

  def edit
  end

  def update
    if @translation.update(update_params)
      notify_presentation_updated
      redirect_to admin_presentation_path(@presentation, locale: @translation.locale), notice: "Presentation updated."
    else
      render :edit, status: :unprocessable_content
    end
  end

  def destroy
    if @translation.destroy
      notify_presentation_updated
      redirect_to admin_presentation_path(@presentation), notice: "Language removed.", status: :see_other
    else
      redirect_to admin_presentation_path(@presentation, locale: @translation.locale),
        alert: @translation.errors.full_messages.to_sentence, status: :see_other
    end
  end

  private
    def set_presentation
      @presentation = Presentation.includes(:translations).find(params[:presentation_id])
    end

    def set_translation
      @translation = @presentation.translations.find_by!(locale: params[:locale])
    end

    def create_params
      params.expect(presentation_translation: %i[locale title body])
    end

    def update_params
      params.expect(presentation_translation: %i[title body])
    end

    def notify_presentation_updated
      Rails.event.notify "presentation.updated", presentation_id: @presentation.id, title: @presentation.reload.title, by_id: Current.user&.id
    end
end
